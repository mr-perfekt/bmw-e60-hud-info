#include "player.h"

#include <dlfcn.h>
#include <string.h>

#include "log.h"

namespace {

const char LIBRARY[] = "/mnt/hbdebug/cpl/libcicplay.so";
const char FUNCTION[] = "cpl_meta_get_now_playing";
const long LOOK_MS = 15000;
const unsigned char PLAYING = 1;

// The beginning of its struct cpl_now_playing (cpl/src/cic/cpl_meta.h), with
// room to spare: the whole of it is written.
struct NowPlaying {
    unsigned sequence;
    unsigned char valid;
    unsigned char state;
    unsigned char others[2];
    info::Track track;
    char rest[1024];
};

}

namespace info {

Player::Player() : get_(0), useless_(false), looked_ms_(-LOOK_MS), told_(true)
{
    memset(&seen_, 0, sizeof seen_);
}

bool Player::find()
{
    if (!get_ && !useless_ && now_ms() - looked_ms_ >= LOOK_MS) {
        looked_ms_ = now_ms();

        // Never loads it: only the CarPlay plugin does.
        if (void *library = dlopen(LIBRARY, RTLD_NOW | RTLD_NOLOAD)) {
            get_ = (GetNowPlaying)dlsym(library, FUNCTION);
            useless_ = !get_;
            log_line(get_ ? "music: CarPlay's plugin found" : "music: this CarPlay plugin does not tell the track");
        }
    }

    return get_ != 0;
}

bool Player::new_track(Track &track)
{
    static NowPlaying now;

    if (!find() || get_(&now) < 0 || !now.valid || now.state != PLAYING) {
        return false;
    }

    now.track.title[sizeof now.track.title - 1] = 0;
    now.track.artist[sizeof now.track.artist - 1] = 0;

    if (memcmp(&seen_, &now.track, sizeof seen_) != 0) {
        seen_ = now.track;
        told_ = false;
        return false;
    }

    if (told_ || (!seen_.title[0] && !seen_.artist[0])) {
        return false;
    }

    told_ = true;
    track = seen_;
    return true;
}

}
