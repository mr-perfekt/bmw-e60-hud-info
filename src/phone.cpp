#include "phone.h"

#include <dlfcn.h>
#include <stdio.h>

#include "hmimain.h"
#include "log.h"

namespace {

using info::Code;
using info::log_line;

const Code TELEPHONE = {0x08C94384, 0x3C, 0x389331C9};       // void *(int): the service object of function block 0x50
const Code CODED_INSTANCE = {0x089A1984, 0x20, 0xEFAF1E9B};  // int (): BT_PHONE_INSTANCE_ID
const Code *const CODES[] = {&TELEPHONE, &CODED_INSTANCE, &info::PROPERTY_VALID};

// In the service: what its calls do, and who calls.
const unsigned CALL_STATE = 0x105C, CALL_INFO = 0x1204;
const char STATE_VTABLE[] = "_ZTVN13CPxyTelephone10CCallStateE";
const char INFO_VTABLE[] = "_ZTVN13CPxyTelephone9CCallInfoE";

// In both: the number of calls and their records of two words.
const unsigned COUNT = 0x74, RECORDS = 0x84;

// HmiMain takes both for a new call that rings; 9 comes during another call.
const unsigned RINGS = 1, RINGS_TOO = 9;

// The number may come a moment after the ringing.
const unsigned ROUNDS_WITHOUT_NUMBER = 2;

const int NONE = -1;

typedef void *(*ServiceObject)(int instance);
typedef int (*CodedInstance)();
typedef const unsigned short *Text;

bool is_a(const char *object, const char *vtable)
{
    const char *found = (const char *)dlsym(RTLD_DEFAULT, vtable);
    return found && *(const char *const *)object == found + 8;
}

const unsigned long *record(char *property, unsigned call)
{
    const unsigned long *records = *(const unsigned long *const *)(property + RECORDS);
    return info::property_valid(property) && records && call < *(unsigned char *)(property + COUNT) ? records + 2 * call : 0;
}

int ringing_call(char *states)
{
    const unsigned long *state;

    for (unsigned call = 0; (state = record(states, call)) != 0; call++) {
        if (*state == RINGS || *state == RINGS_TOO) {
            return call;
        }
    }

    return NONE;
}

}

namespace info {

Phone::Phone() : service_(0), told_(false), rounds_(0)
{
}

void Phone::start()
{
    if (!same_code(CODES, sizeof CODES / sizeof CODES[0])) {
        return;
    }

    int instance = ((CodedInstance)CODED_INSTANCE.address)();
    char *service = instance ? (char *)((ServiceObject)TELEPHONE.address)(instance) : 0;

    if (service && is_a(service + CALL_STATE, STATE_VTABLE) && is_a(service + CALL_INFO, INFO_VTABLE)) {
        service_ = service;
    }

    char text[80];
    snprintf(text, sizeof text, "phone: telephone %d %s", instance,
             service_ ? "found" : instance ? "not as expected" : "is the display's own");
    log_line(text);
}

void Phone::look(Display &display, bool wanted)
{
    if (!service_) {
        return;
    }

    int call = wanted ? ringing_call(service_ + CALL_STATE) : NONE;

    if (call == NONE) {
        if (told_) {
            display.end_call();
        }

        told_ = false;
        rounds_ = 0;
        return;
    }

    const unsigned long *who = record(service_ + CALL_INFO, call);
    bool known = who && ((*(Text *)&who[0])[0] || (*(Text *)&who[1])[0]);

    if (!told_ && (known || ++rounds_ >= ROUNDS_WITHOUT_NUMBER)) {
        display.show_call(known ? (Text)who[0] : 0, known ? (Text)who[1] : 0);
        told_ = true;
    }
}

}
