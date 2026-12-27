// The track CarPlay plays. The CarPlay plugin (wdijahah/bmw-cic-mmi) keeps what
// the phone tells it in its library, which is in this same process, and has a
// function for others to read it. Without that plugin there is never a track.
#ifndef INFO_PLAYER_H
#define INFO_PLAYER_H

namespace info {

// UTF-8.
struct Track {
    char title[128];
    char artist[128];
};

class Player {
public:
    Player();

    // True once for each track, when it plays and its texts are complete: the
    // phone sends title and artist one after the other.
    bool new_track(Track &track);

private:
    typedef int (*GetNowPlaying)(void *now_playing);

    bool find();

    GetNowPlaying get_;
    bool useless_;    // a CarPlay plugin without that function
    long looked_ms_;
    Track seen_;
    bool told_;
};

}

#endif
