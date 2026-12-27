// A box "Entertainment" in the CIC's menu Settings > Head-up display > Information
// displayed. BMW knows no such row; it is made from a copy of another one.
#ifndef INFO_MENU_H
#define INFO_MENU_H

#include "settings.h"

namespace info {

// On HmiMain's own thread, again and again: adds the row where it is missing.
class Menu {
public:
    explicit Menu(Settings &settings);

    void start();
    void add_box();

private:
    bool usable_;
};

}

#endif
