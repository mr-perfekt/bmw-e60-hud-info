// What the driver has ticked in the CIC's menu Settings > Head-up display >
// Information displayed, as the display itself reported it last.
#ifndef INFO_SETTINGS_H
#define INFO_SETTINGS_H

namespace info {

// Everything here on HmiMain's own thread.
class Settings {
public:
    Settings();

    // Compares HmiMain's code; without it nothing is known.
    void start();

    void read();

    // The display's own setting, one for each key; false while it is not known.
    bool music_on() const;
    void switch_music(bool on);

    // The value the display's answers arrive in, 0 if there is none.
    void *status() const;

private:
    char *service() const;

    enum { UNKNOWN = -1 };

    bool usable_;
    int contents_, more_;
};

}

#endif
