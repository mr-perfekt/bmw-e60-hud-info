// The head-up display's own music picture (MOST function block 0x82, function
// 0xC00). BMW never finished it: no part of the CIC sends it, and it stays dark
// unless the display is coded for it (ENTERTAINMENT_AUSSTATTUNG). How to reach
// the display through HmiMain was found by m-zeb and Pedro98XX
// (github.com/Pedro98XX/bmw-cic-hud-carplay, GPL-3.0), JayJay3071 and
// josemalm32; the way messages are sent and answered here follows Pedro98XX's
// code.
#ifndef INFO_DISPLAY_H
#define INFO_DISPLAY_H

namespace info {

// The menu's own messages to the display switch music and calls off, as BMW has
// no boxes for them there. From now on they carry these bits as well.
void keep_selected(unsigned contents, unsigned more);

// Everything here on HmiMain's own thread.
class Display {
public:
    Display();

    // Compares HmiMain's code and puts two functions of ours into its method
    // tables; false if this is not the HmiMain it was written for.
    bool install();

    // Up for 4 s in the navigation's place; then the display itself brings back
    // what was there. UTF-8. Not while a route is on.
    void show_track(const char *title, const char *artist);

    // For as long as the display's coding says, 5 s by default, also in place of
    // a route. UTF-16 with a zero at the end, or 0.
    void show_call(const unsigned short *number, const unsigned short *name);
    void end_call();

private:
    enum { MESSAGE_SIZE = 200 };

    void add_byte(unsigned value);
    void add_word(unsigned value);
    void add_text(const unsigned short *text, unsigned length);
    void add_line(const char *text);
    void add_field(const unsigned short *text, unsigned size);
    void report(const char *state);
    bool navigation_guides();
    char *channel();
    bool send(char *channel, unsigned block, unsigned function, unsigned operation);
    bool tell_call_state(char *channel, unsigned state);

    bool usable_;
    unsigned char number_;
    const char *state_;
    unsigned length_;
    unsigned char data_[MESSAGE_SIZE];
};

}

#endif
