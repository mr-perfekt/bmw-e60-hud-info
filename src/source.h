// A music source of the CIC's own. HmiMain has a media service for each, which
// knows the track's texts: the hard disk's is told them with every new file,
// the others' have to ask. All of it on HmiMain's own thread.
#ifndef INFO_SOURCE_H
#define INFO_SOURCE_H

#include <pthread.h>

#include "player.h"

namespace info {

class Source {
public:
    enum Way { TOLD, ASKS };

    Source(unsigned instance, const char *name, Way way);

    // True once for each track, while it plays.
    bool new_track(Track &track);

    const char *name() const;
    void stop();

private:
    // HmiMain calls back with the address of the target, so that one is first.
    struct Listener {
        unsigned long target[5];
        Source *source;
    };

    static void on_nothing(void *target, void *property);
    static void on_track(void *target, void *property);
    static void on_answer(void *target, unsigned handle, unsigned first, int offset, unsigned count,
                          const void *fields, unsigned total, const char *list);

    bool listen();
    void watch_position();
    bool plays() const;
    void ask_soon();
    void ask();
    bool read_file(Track &track) const;

    unsigned instance_;
    const char *name_;
    Way way_;
    char *service_;
    bool failed_;
    long looked_ms_, found_ms_;
    pthread_t thread_;
    Listener listener_;
    int position_;
    long moved_ms_;
    unsigned char number_;    // of the last question
    unsigned asks_left_;
    long ask_ms_;
    bool answered_;
    Track answer_, seen_;
};

}

#endif
