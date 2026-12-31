#include "settings.h"

#include <stdio.h>

#include "display.h"
#include "hmimain.h"
#include "log.h"

namespace {

using info::Code;

const Code SETTINGS = {0x08BD24BC, 0x50, 0x1BEDC70E};      // void *(int): the service object of function block 0xE1
const Code SELECT = {0x08BD2614, 0x124, 0xA25049A7};     // int (function, profile, contents, brightness, more, rotation)
const Code *const CODES[] = {&SETTINGS, &SELECT, &info::PROPERTY_VALID};

const unsigned long SETTINGS_TABLE = 0x09210388;
const unsigned long STATUS_TABLE = 0x092102E8;
const unsigned SELECTION = 0x6C8;
const unsigned STATUS = 0x738;
const unsigned STATUS_CONTENTS = 136;
const unsigned STATUS_MORE_CONTENTS = 140;

const int NOT_AVAILABLE = 0xFF;
const unsigned UNCHANGED = 0xFF;
const int CONTENTS_CALLS = 0x40;
const int MORE_MUSIC = 0x01;

typedef void *(*ServiceObject)(int instance);
typedef int (*Select)(void *function, unsigned profile, unsigned contents, unsigned brightness, unsigned more,
                      unsigned rotation);

}

namespace info {

Settings::Settings() : usable_(false), contents_(UNKNOWN), more_(UNKNOWN)
{
}

void Settings::start()
{
    usable_ = same_code(CODES, sizeof CODES / sizeof CODES[0]);
}

char *Settings::service() const
{
    char *settings = usable_ ? (char *)((ServiceObject)SETTINGS.address)(0) : 0;
    return settings && *(unsigned long *)settings == SETTINGS_TABLE ? settings : 0;
}

void *Settings::status() const
{
    char *settings = service();
    return settings && *(unsigned long *)(settings + STATUS) == STATUS_TABLE ? settings + STATUS : 0;
}

void Settings::read()
{
    char *values = (char *)status();

    if (!values || !property_valid(values)) {
        return;
    }

    int contents = *(int *)(values + STATUS_CONTENTS);
    int more = *(int *)(values + STATUS_MORE_CONTENTS);

    if (contents == NOT_AVAILABLE || more == NOT_AVAILABLE || (contents == contents_ && more == more_)) {
        return;
    }

    contents_ = contents;
    more_ = more;
    keep_selected(contents_ & CONTENTS_CALLS, more_ & MORE_MUSIC);
    char line[60];
    snprintf(line, sizeof line, "menu: display shows %02X %02X", contents_, more_);
    log_line(line);
}

bool Settings::on(Box box) const
{
    return more_ != UNKNOWN && (box == ENTERTAINMENT ? more_ & MORE_MUSIC : contents_ & CONTENTS_CALLS);
}

void Settings::switch_box(Box box, bool on)
{
    char *settings = service();

    if (!settings || more_ == UNKNOWN) {
        return;
    }

    int contents = contents_, more = more_;
    int &byte = box == ENTERTAINMENT ? more : contents;
    int bit = box == ENTERTAINMENT ? MORE_MUSIC : CONTENTS_CALLS;
    byte = on ? byte | bit : byte & ~bit;
    keep_selected(contents & CONTENTS_CALLS, more & MORE_MUSIC);
    ((Select)SELECT.address)(settings + SELECTION, 0, contents, UNCHANGED, more, UNCHANGED);
}

}
