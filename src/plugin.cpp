// HUD info plugin for the BMW CIC (HmiMain B1107-501-1121A, QNX 6.3.2, SH4).
// Shows title and artist of a new track on the factory head-up display for a few
// seconds, with the picture BMW put into the display for it and never used, and
// adds the boxes "Entertainment" and "Incoming call" to the display's menu. An
// incoming call is passed on to the display, which listens to another telephone.
//
// A thread looks once a second whether there is something to do; all that
// touches HmiMain is done on HmiMain's own thread.
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "display.h"
#include "framework.h"
#include "log.h"
#include "menu.h"
#include "phone.h"
#include "player.h"
#include "settings.h"
#include "source.h"

#define PLUGIN_VERSION "1.1"

using info::LOG_DIR;
using info::log_line;
using info::log_thread;
using info::now_ms;

namespace {

const char STRIKES_FILE[] = "/mnt/hbdebug/hudinfo/strikes";

const long START_DELAY_MS = 10000;
const long LOOK_MS = 1000;
const long RISK_MS = 20000;

const unsigned THREAD_STACK = 65536;
const unsigned RUNNABLE_WORDS = 16;
const unsigned RUNNABLE_METHODS = 12;

// HmiMain's job queue for its own thread, as in the tyre pressure plugin.
const unsigned long CURRENT_PROC_UNIT = 0x08D5B544;
const unsigned EXECUTOR_OFFSET = 0x3C8;
const unsigned long EXECUTOR_VTABLE = 0x0922C14C;
const unsigned long EXECUTOR_ADD = 0x08D5E9C0;

const unsigned char CURRENT_PROC_UNIT_BYTES[] = {0x86, 0x2F, 0xC6, 0x2F, 0xE6, 0x2F, 0x22, 0x4F,
                                                 0x12, 0xC7, 0x12, 0xDC, 0x0C, 0x3C, 0x12, 0xD1};
const unsigned char EXECUTOR_ADD_BYTES[] = {0x86, 0x2F, 0x96, 0x2F, 0xA6, 0x2F, 0xB6, 0x2F,
                                            0xC6, 0x2F, 0xD6, 0x2F, 0xE6, 0x2F, 0x22, 0x4F};

typedef void *(*CurrentProcUnit)();
typedef void (*Job)(void *object, int, void *runnable);
typedef int (*ExecutorAdd)(void *executor, void *object, Job job, int zero, void *runnable);
typedef void (*RunnableMethod)(void *self);

bmw::PluginApp *app;
void *executor;
unsigned long job_runnable[RUNNABLE_WORDS];
RunnableMethod job_methods[RUNNABLE_METHODS];

pthread_t worker;
bool worker_started;
volatile bool ending;

// Set by our own thread, used on HmiMain's.
volatile bool job_queued;
volatile bool install_wanted;
volatile bool track_wanted;
info::Track track;

// On HmiMain's thread only.
info::Source sources[] = {info::Source(32, "hard disk", info::Source::TOLD),
                          info::Source(14, "Bluetooth", info::Source::ASKS),
                          info::Source(12, "USB 1", info::Source::ASKS),
                          info::Source(13, "USB 2", info::Source::ASKS)};
const unsigned SOURCES = sizeof sources / sizeof sources[0];
info::Display display;
info::Phone phone;

// Set on HmiMain's thread.
info::Settings settings;
info::Menu menu(settings);
volatile bool installed;

bool running()
{
    return !ending;
}

void rest(long ms)
{
    for (long until = now_ms() + ms; running() && now_ms() < until;) {
        long left = until - now_ms();
        usleep((left < 200 ? left : 200) * 1000);
    }
}

// A file as long as the number of times the plugin did something risky and
// did not get past it. With two of them it stays off until the stick installs
// it again, so that it cannot keep the unit restarting.
int strikes(const char *file)
{
    struct stat found;
    return stat(file, &found) == 0 ? (int)found.st_size : 0;
}

void risk_begins(const char *file)
{
    mkdir(LOG_DIR, 0755);
    int fd = open(file, O_WRONLY | O_CREAT | O_APPEND, 0644);

    if (fd >= 0) {
        write(fd, "x", 1);
        close(fd);
        // The new directory entry too: a crash resets the unit within seconds.
        sync();
    }
}

void risk_over(const char *file)
{
    unlink(file);
}

void runnable_method(void *)
{
}

void show(const info::Track &now, const char *from)
{
    char text[60];
    snprintf(text, sizeof text, "music: a new track, %s", from);
    log_line(text);
    display.show_track(now.title, now.artist);
}

void hmi_job(void *, int, void *)
{
    if (install_wanted) {
        install_wanted = false;
        installed = display.install();
        settings.start();
        menu.start();
        phone.start();
    }

    if (installed) {
        settings.read();
        menu.add_boxes();
        phone.look(display, settings.on(info::INCOMING_CALL));

        if (track_wanted) {
            track_wanted = false;
            show(track, "CarPlay");
        }

        for (unsigned i = 0; settings.on(info::ENTERTAINMENT) && i < SOURCES; i++) {
            info::Track own;

            if (sources[i].new_track(own)) {
                show(own, sources[i].name());
            }
        }
    }

    job_queued = false;
}

void queue_job()
{
    if (!job_queued) {
        job_queued = true;

        if (((ExecutorAdd)EXECUTOR_ADD)(executor, app, &hmi_job, 0, job_runnable) == -1) {
            job_queued = false;
        }
    }
}

void *work(void *)
{
    info::Player player;
    rest(START_DELAY_MS);
    risk_begins(STRIKES_FILE);
    install_wanted = true;
    long started_ms = now_ms();
    bool risky = true;

    while (running()) {
        // The box just ticked: the track that plays already is new, too.
        if (settings.on(info::ENTERTAINMENT) && !track_wanted && player.new_track(track)) {
            track_wanted = true;
        }

        queue_job();
        rest(LOOK_MS);

        if (risky && running() && now_ms() - started_ms >= RISK_MS) {
            risky = false;
            risk_over(STRIKES_FILE);
        }
    }

    return 0;
}

bool same_code()
{
    return memcmp((const void *)CURRENT_PROC_UNIT, CURRENT_PROC_UNIT_BYTES, sizeof CURRENT_PROC_UNIT_BYTES) == 0 &&
           memcmp((const void *)EXECUTOR_ADD, EXECUTOR_ADD_BYTES, sizeof EXECUTOR_ADD_BYTES) == 0;
}

void start()
{
    if (strikes(STRIKES_FILE) >= 2) {
        log_line("the last two uses did not end: off until it is installed again");
        return;
    }

    if (!same_code()) {
        log_line("not HmiMain B1107-501-1121A: off");
        return;
    }

    char *unit = (char *)((CurrentProcUnit)CURRENT_PROC_UNIT)();
    void *found = unit ? unit + EXECUTOR_OFFSET : 0;

    if (!found || *(unsigned long *)found != EXECUTOR_VTABLE) {
        log_line("no job queue on this thread: off");
        return;
    }

    for (unsigned i = 0; i < RUNNABLE_METHODS; i++) {
        job_methods[i] = &runnable_method;
    }

    job_runnable[0] = (unsigned long)job_methods;
    executor = found;
    pthread_attr_t attributes;
    pthread_attr_init(&attributes);
    pthread_attr_setstacksize(&attributes, THREAD_STACK);
    worker_started = pthread_create(&worker, &attributes, &work, 0) == 0;
    pthread_attr_destroy(&attributes);
    log_line(worker_started ? "started" : "no thread");
}

}

extern "C" void *info_create(bmw::IDispatcher &dispatcher, const char *name, const bmw::Bundle &dependencies,
                              const bmw::Bundle &parameters)
{
    log_thread("create " PLUGIN_VERSION " built " __DATE__ " " __TIME__);
    app = new bmw::PluginApp(dispatcher, bmw::BasicString<char>(name), dependencies, parameters);

    if (!app) {
        log_line("no memory for PluginApp");
        return 0;
    }

    start();
    return app;
}

// The two functions put into HmiMain's tables stay there: HmiMain only
// destroys a plugin when it ends itself, and answers may still come.
extern "C" void info_destroy(void *plugin)
{
    log_thread("destroy");
    ending = true;

    if (worker_started) {
        pthread_join(worker, 0);
    }

    for (unsigned i = 0; i < SOURCES; i++) {
        sources[i].stop();
    }

    delete static_cast<bmw::PluginApp *>(plugin);
    app = 0;
}

// HmiMain looks this object up by name after loading the library. The first
// three words are left zero, as working third-party plugins leave them.
extern "C" {

struct PluginAppInfo {
    unsigned reserved[3];
    void *(*create)(bmw::IDispatcher &, const char *, const bmw::Bundle &, const bmw::Bundle &);
    void (*destroy)(void *);
};

typedef char plugin_app_info_is_20_bytes[sizeof(PluginAppInfo) == 20 ? 1 : -1];

PluginAppInfo pluginAppInfo = {{0, 0, 0}, &info_create, &info_destroy};
}
