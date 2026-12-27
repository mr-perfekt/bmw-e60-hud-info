#include "source.h"

#include <dlfcn.h>
#include <stdio.h>
#include <string.h>

#include "hmimain.h"
#include "log.h"

namespace {

using info::Code;
using info::Track;

// CPxyAuxiliaryInput *(unsigned instance)
const Code MEDIA_SERVICE = {0x08B63E88, 0x4C, 0x7D236DF3};

// void *(): 0 on a thread without services, where MEDIA_SERVICE would crash.
const Code SERVICE_MANAGER = {0x08D2AB44, 0x28, 0x12F42FB2};

// CDelegateTarget(void *self) and its destructor, which drops its listeners.
const Code DELEGATE_TARGET = {0x08201B38, 0x20, 0xEBFBF56D};
const Code DELEGATE_TARGET_DONE = {0x08D6DD88, 0x40, 0xDF29D628};

// int (void *property, void *target, callback, 0): 0 when refused. The same for a question's answers.
const Code ADD_PROPERTY_LISTENER = {0x082C2130, 0x40, 0xD4A2845E};
const Code ADD_ANSWER_LISTENER = {0x082CD368, 0x30, 0x93E8C375};

// SelectCurrentAudioListInfo: int (void *question, handle, first, offset, count, fields)
const Code ASK = {0x08B66EF4, 0xD8, 0x11CE18CB};

const Code *const CODES[] = {&MEDIA_SERVICE,         &SERVICE_MANAGER,     &DELEGATE_TARGET, &DELEGATE_TARGET_DONE,
                             &ADD_PROPERTY_LISTENER, &ADD_ANSWER_LISTENER, &ASK,             &info::PROPERTY_VALID};

// In the service: time in the track, number of the track, record of the file, the question and its answers.
const unsigned POSITION = 0xE60, TRACK = 0x1174, FILE_RECORD = 0x2080, QUESTION = 0x1848, ANSWERS = 0x18D4;
const char FILE_VTABLE[] = "_ZTVN18CPxyAuxiliaryInput26CCurrentAudioFileInfoAuxInE";
const char QUESTION_VTABLE[] = "_ZTVN18CPxyAuxiliaryInput27CSelectCurrentAudioListInfoE";
const unsigned POSITION_MS = 0x80;

// A list is {records, count}.
const unsigned FILE_LIST = 0x84;
const unsigned RECORD_TITLE = 4, RECORD_ARTIST = 8;

// HmiMain's own askers have the numbers 2 to 12 in the handle's upper byte.
const unsigned OUR_ASKER = 0x4C;
const unsigned char TITLE_ARTIST_ALBUM[4] = {0x1C, 0, 0, 0};

const long LOOK_MS = 15000;
const int NO_POSITION = -1;
const long STANDS_MS = 5000;
const int JUMP_BACK_MS = 1500;

// Asked twice: a phone may send the new texts a little after the new number.
const unsigned QUESTIONS = 2;
const long ASK_AGAIN_MS = 3000;

typedef void *(*MediaService)(unsigned instance);
typedef void *(*ServiceManager)();
typedef void (*DelegateTarget)(void *self);
typedef int (*AddPropertyListener)(void *property, void *target, void (*callback)(void *, void *), unsigned zero);
typedef void (*Answer)(void *, unsigned, unsigned, int, unsigned, const void *, unsigned, const char *);
typedef void (*AddAnswerListener)(void *answers, void *target, Answer callback, unsigned zero);
typedef int (*Ask)(void *question, unsigned handle, unsigned first, int offset, unsigned count,
                   const unsigned char *fields);

// HmiMain's string is a pointer to UTF-16 with a zero at the end.
void copy_text(char *out, unsigned size, const char *field)
{
    const unsigned short *in = *(const unsigned short *const *)field;
    unsigned used = 0;

    while (in && *in && used + 4 <= size) {
        unsigned c = *in++;

        if (c < 0x80) {
            out[used++] = c;
        } else if (c < 0x800) {
            out[used++] = 0xC0 | c >> 6;
            out[used++] = 0x80 | (c & 0x3F);
        } else {
            out[used++] = 0xE0 | c >> 12;
            out[used++] = 0x80 | (c >> 6 & 0x3F);
            out[used++] = 0x80 | (c & 0x3F);
        }
    }

    memset(out + used, 0, size - used);
}

bool copy_record(Track &track, const char *list)
{
    const char *record = *(const char *const *)list;

    if (!record || !*(const unsigned short *)(list + 4)) {
        return false;
    }

    copy_text(track.title, sizeof track.title, record + RECORD_TITLE);
    copy_text(track.artist, sizeof track.artist, record + RECORD_ARTIST);
    return true;
}

bool is_a(const char *object, const char *vtable)
{
    const char *found = (const char *)dlsym(RTLD_DEFAULT, vtable);
    return found && *(const char *const *)object == found + 8;
}

}

namespace info {

Source::Source(unsigned instance, const char *name, Way way)
    : instance_(instance), name_(name), way_(way), service_(0), failed_(false), looked_ms_(-LOOK_MS), found_ms_(0),
      position_(NO_POSITION), moved_ms_(-STANDS_MS), number_(0), asks_left_(0), ask_ms_(0), answered_(false)
{
    memset(&answer_, 0, sizeof answer_);
    memset(&seen_, 0, sizeof seen_);
}

const char *Source::name() const
{
    return name_;
}

void Source::on_nothing(void *, void *)
{
}

void Source::on_track(void *target, void *)
{
    ((Listener *)target)->source->ask_soon();
}

void Source::on_answer(void *target, unsigned handle, unsigned, int, unsigned, const void *, unsigned, const char *list)
{
    Source *source = ((Listener *)target)->source;

    if ((handle & 0xFFFF) == (OUR_ASKER << 8 | source->number_) && copy_record(source->answer_, list)) {
        source->answered_ = true;
    }
}

bool Source::listen()
{
    if (service_ || failed_ || now_ms() - looked_ms_ < LOOK_MS) {
        return service_ != 0;
    }

    looked_ms_ = now_ms();
    failed_ = !same_code(CODES, sizeof CODES / sizeof CODES[0]);

    if (failed_ || !((ServiceManager)SERVICE_MANAGER.address)()) {
        return false;
    }

    char *service = (char *)((MediaService)MEDIA_SERVICE.address)(instance_);

    if (!service) {
        return false;
    }

    failed_ = !is_a(service + FILE_RECORD, FILE_VTABLE) || !is_a(service + QUESTION, QUESTION_VTABLE);
    char text[80];
    snprintf(text, sizeof text, "music: %s %s", name_, failed_ ? "not as expected" : "found");
    log_line(text);

    if (failed_) {
        return false;
    }

    service_ = service;
    found_ms_ = now_ms();
    thread_ = pthread_self();
    listener_.source = this;
    ((DelegateTarget)DELEGATE_TARGET.address)(listener_.target);
    AddPropertyListener add = (AddPropertyListener)ADD_PROPERTY_LISTENER.address;
    add(service + POSITION, listener_.target, &on_nothing, 0);

    if (way_ == TOLD) {
        add(service + FILE_RECORD, listener_.target, &on_nothing, 0);
    } else {
        ((AddAnswerListener)ADD_ANSWER_LISTENER.address)(service + ANSWERS, listener_.target, &on_answer, 0);
        add(service + TRACK, listener_.target, &on_track, 0);
    }

    return true;
}

// A track that starts again at the front may have kept its number.
void Source::watch_position()
{
    int position = property_valid(service_ + POSITION) ? *(int *)(service_ + POSITION + POSITION_MS) : NO_POSITION;

    if (position == position_) {
        return;
    }

    if (position != NO_POSITION && position_ != NO_POSITION) {
        moved_ms_ = now_ms();

        if (position < position_ - JUMP_BACK_MS) {
            ask_soon();
        }
    }

    position_ = position;
}

// The hard disk still knows its last file when something else is on. Its time
// stands then; a phone that tells no time is taken at its word.
bool Source::plays() const
{
    return position_ == NO_POSITION ? now_ms() - found_ms_ >= STANDS_MS : now_ms() - moved_ms_ < STANDS_MS;
}

void Source::ask_soon()
{
    if (way_ == ASKS) {
        asks_left_ = QUESTIONS;
        ask_ms_ = now_ms();
    }
}

void Source::ask()
{
    if (asks_left_ && now_ms() - ask_ms_ >= 0) {
        asks_left_--;
        ask_ms_ = now_ms() + ASK_AGAIN_MS;
        number_++;
        ((Ask)ASK.address)(service_ + QUESTION, OUR_ASKER << 8 | number_, 0, 0, 1, TITLE_ARTIST_ALBUM);
    }
}

bool Source::read_file(Track &track) const
{
    return property_valid(service_ + FILE_RECORD) && copy_record(track, service_ + FILE_RECORD + FILE_LIST);
}

bool Source::new_track(Track &track)
{
    if (!listen()) {
        return false;
    }

    watch_position();
    ask();
    Track now = answer_;

    if (way_ == ASKS ? !answered_ : !read_file(now)) {
        return false;
    }

    if (memcmp(&seen_, &now, sizeof now) == 0 || !plays()) {
        return false;
    }

    seen_ = now;
    track = now;
    return now.title[0] || now.artist[0];
}

void Source::stop()
{
    if (service_ && pthread_equal(pthread_self(), thread_)) {
        ((DelegateTarget)DELEGATE_TARGET_DONE.address)(listener_.target);
        service_ = 0;
    }
}

}
