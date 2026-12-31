// The boxes "Entertainment" and "Incoming call" in the CIC's menu Settings >
// Head-up display > Information displayed. BMW knows no such rows; they are made
// from copies of another one.
#ifndef INFO_MENU_H
#define INFO_MENU_H

#include "settings.h"

namespace info {

// On HmiMain's own thread, again and again: adds the rows where they are missing.
class Menu {
public:
    explicit Menu(Settings &settings);

    void start();
    void add_boxes();

private:
    bool usable_;
};

}

#endif
