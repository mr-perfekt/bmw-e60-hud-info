// The display can show an incoming call, but it listens to telephone 0 only, and
// a Combox is telephone 1 to 3. HmiMain knows its calls; they are told to the
// display from here, as telephone 0 would. All of it on HmiMain's own thread.
#ifndef INFO_PHONE_H
#define INFO_PHONE_H

#include "display.h"

namespace info {

class Phone {
public:
    Phone();

    // Compares HmiMain's code and looks for its telephone.
    void start();

    // Again and again: tells the display when a call begins to ring and when it ends.
    void look(Display &display, bool wanted);

private:
    char *service_;
    bool told_;
    unsigned rounds_;    // since it rings
};

}

#endif
