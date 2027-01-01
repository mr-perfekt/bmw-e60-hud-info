#include "display.h"

#include <dlfcn.h>
#include <stdio.h>
#include <string.h>

#include "hmimain.h"
#include "log.h"

namespace {

using info::Code;
using info::log_line;

// Functions of HmiMain.
const Code TERMINAL = {0x08CE68F8, 0x3A, 0xF3DDADC0};           // void *(int): the terminal's service object
const Code NAVIGATION = {0x08C103A8, 0x3A, 0xC10C1B1E};         // void *(int): the navigation's
const Code MESSAGE_NEW = {0x08D1E8E0, 0x2A, 0x8BC69E75};        // void (message, -1)
const Code MESSAGE_ADDRESS = {0x08D1A384, 0xC2, 0xA4112D55};    // int (function, message, operation)
const Code MESSAGE_ADD_WORD = {0x08D1DF60, 0x20, 0x86584B49};
const Code MESSAGE_ADD_BYTE = {0x08D1DE10, 0x20, 0x16478591};
const Code MESSAGE_SEND = {0x08D1A46C, 0xA6, 0xE98EF3E2};
const Code MESSAGE_DONE = {0x0820CAC0, 0x14, 0xED2848D2};
const Code INCOMING = {0x08D15DA8, 0xE8, 0xED3900E7};           // calls slot 11 with the message in r11
const Code TO_GATEWAY = {0x08D080E4, 0x3AC, 0x3BAB59BA};        // slot 18 of CSvcPlatformHB

const Code *const CODES[] = {&TERMINAL,         &NAVIGATION,       &MESSAGE_NEW,  &MESSAGE_ADDRESS,
                             &MESSAGE_ADD_WORD, &MESSAGE_ADD_BYTE, &MESSAGE_SEND, &MESSAGE_DONE,
                             &INCOMING,         &TO_GATEWAY,       &info::PROPERTY_VALID};

const unsigned long TERMINAL_TABLE = 0x09226F04;
const unsigned SLOT_UNKNOWN_ANSWER = 11;
const unsigned long UNKNOWN_ANSWER = 0x08D0C93C;
const unsigned long PLATFORM_TABLE = 0x09228D8C;
const unsigned SLOT_TO_GATEWAY = 18;

// In the terminal's service object.
const unsigned TERMINAL_LINK = 52;
const unsigned TERMINAL_STATE = 88;
const int CONNECTED = 2;
const unsigned TERMINAL_FUNCTION = 1736;
const unsigned FUNCTION_OWNER = 20;

const unsigned long GUIDANCE_VTABLE = 0x0921874C;
const unsigned GUIDANCE_MEMBER = 5312;
const unsigned GUIDANCE_ON = 124;

const unsigned TERMINAL_BLOCK = 0x82, SHOW_MUSIC = 0xC00;
const unsigned MUSIC_MP3 = 8;
const unsigned MUSIC_LINE = 18;

// The menu's message: profile (2 bytes), contents, brightness, more contents, rotation.
const unsigned SETTINGS_BLOCK = 0xE1, SELECT = 0x400, SELECT_LENGTH = 6, SELECT_CONTENTS = 2, SELECT_MORE = 4;

// What a telephone reports: the state and kind of two calls, number and name of two calls.
const unsigned TELEPHONE_BLOCK = 0x50, CALL_STATE = 0x253, CALL_INFO = 0x25A;
const unsigned IDLE = 0, RINGS = 1;
const unsigned NUMBER_SIZE = 40, NAME_SIZE = 50;

const unsigned SET = 0;
const unsigned STATUS = 0x0C, RESULT = 0x0D;

typedef void *(*ServiceObject)(int instance);
typedef void (*MessageNew)(void *message, int);
typedef int (*MessageAddress)(void *function, void *message, int operation);
typedef int (*MessageAdd)(void *message, unsigned value);
typedef int (*MessageSend)(void *function, void *message);
typedef void (*MessageDone)(void *message);
typedef int (*ToGateway)(void *self, unsigned own, unsigned device, unsigned block, unsigned instance,
                         unsigned function, unsigned operation, unsigned length, const unsigned char *data);

volatile unsigned char kept_contents, kept_more;
volatile unsigned refused_count;

// What was in HmiMain's method tables before: its own functions, or another plugin's.
volatile unsigned long next_answer, next_gateway;

// HmiMain's own function, or one that another plugin has put in its place.
bool can_follow(unsigned long there, unsigned long own)
{
    Dl_info library;

    if (there == own) {
        return true;
    }

    if (!there || !dladdr((void *)there, &library) || !library.dli_fname) {
        return false;
    }

    char text[160];
    snprintf(text, sizeof text, "display: shared with another plugin, %08lX in %s", there, library.dli_fname);
    log_line(text);
    return true;
}

// UTF-8 to UTF-16; what is no letter of the first 65536, like an emoji, is left
// out, as the display does with letters it has no picture of.
unsigned decode(const char *text, unsigned short *units, unsigned size)
{
    const unsigned char *at = (const unsigned char *)text;
    unsigned length = 0;

    while (*at && length < size) {
        unsigned first = *at++;
        unsigned more = first < 0xC0 ? 0 : first < 0xE0 ? 1 : first < 0xF0 ? 2 : 3;
        unsigned letter = more ? first & (0x3F >> more) : first;

        for (; more && (*at & 0xC0) == 0x80; more--) {
            letter = letter << 6 | (*at++ & 0x3F);
        }

        if (!more && letter < 0x10000 && !(first >= 0x80 && first < 0xC0)) {
            units[length++] = (unsigned short)letter;
        }
    }

    return length;
}

}

// HmiMain does not know the answers to the music and would make an error of
// each. Returns 0 for those, for all others the function to go on to.
extern "C" unsigned long info_answer(void *, unsigned function, const unsigned char *message)
{
    if (!message || function != SHOW_MUSIC || *(const unsigned short *)(message + 6) != function) {
        return next_answer;
    }

    if (message[8] != STATUS && message[8] != RESULT) {
        refused_count = refused_count + 1;
    }

    return 0;
}

// The caller keeps the message in r11: hand it on as the third argument, and
// leave it in r11 for the next function, which may be another plugin's.
extern "C" int info_unknown_answer(void *, unsigned);
__asm__(".text\n\t.align 2\n\t.globl info_unknown_answer\n\t.type info_unknown_answer,@function\n"
        "info_unknown_answer:\n\tmov.l r4,@-r15\n\tmov.l r5,@-r15\n\tsts.l pr,@-r15\n"
        "\tmov.l 1f,r0\n\tbsrf r0\n\tmov r11,r6\n"
        "2:\tlds.l @r15+,pr\n\tmov.l @r15+,r5\n\tmov.l @r15+,r4\n"
        "\ttst r0,r0\n\tbt 3f\n\tjmp @r0\n\tnop\n"
        "3:\trts\n\tmov #1,r0\n"
        "\t.align 2\n1:\t.long info_answer-2b\n");

// Every MOST message of HmiMain passes here; only the menu's selection changes.
extern "C" int info_to_gateway(void *self, unsigned own, unsigned device, unsigned block, unsigned instance,
                               unsigned function, unsigned operation, unsigned length, const unsigned char *data)
{
    unsigned char selection[SELECT_LENGTH];

    if ((block & 0xFF) == SETTINGS_BLOCK && (function & 0xFFFF) == SELECT && operation == SET &&
        length == SELECT_LENGTH && data) {
        memcpy(selection, data, sizeof selection);
        // FF leaves a byte as it is, and stays FF here.
        selection[SELECT_CONTENTS] |= kept_contents;
        selection[SELECT_MORE] |= kept_more;
        data = selection;
    }

    return ((ToGateway)next_gateway)(self, own, device, block, instance, function, operation, length, data);
}

namespace info {

void keep_selected(unsigned contents, unsigned more)
{
    kept_contents = contents;
    kept_more = more;
}

Display::Display() : usable_(false), number_(0), state_(0), length_(0)
{
}

bool Display::install()
{
    if (!same_code(CODES, sizeof CODES / sizeof CODES[0])) {
        return false;
    }

    volatile unsigned long *answer = (volatile unsigned long *)TERMINAL_TABLE + SLOT_UNKNOWN_ANSWER;
    volatile unsigned long *gateway = (volatile unsigned long *)PLATFORM_TABLE + SLOT_TO_GATEWAY;

    if (!can_follow(*answer, UNKNOWN_ANSWER) || !can_follow(*gateway, TO_GATEWAY.address)) {
        char text[100];
        snprintf(text, sizeof text, "method tables not as expected: %08lX %08lX", *answer, *gateway);
        log_line(text);
        return false;
    }

    next_answer = *answer;
    next_gateway = *gateway;
    *answer = (unsigned long)&info_unknown_answer;
    *gateway = (unsigned long)&info_to_gateway;
    usable_ = true;
    return true;
}

void Display::add_byte(unsigned value)
{
    if (length_ < MESSAGE_SIZE) {
        data_[length_++] = (unsigned char)value;
    }
}

void Display::add_word(unsigned value)
{
    add_byte(value >> 8 & 0xFF);
    add_byte(value & 0xFF);
}

void Display::add_text(const unsigned short *text, unsigned length)
{
    add_byte(0);

    for (unsigned i = 0; i < length; i++) {
        add_word(text[i]);
    }

    add_word(0);
}

// The display refuses a longer line, so that one ends after a whole word if it can.
void Display::add_line(const char *text)
{
    unsigned short units[MUSIC_LINE + 1];
    unsigned length = decode(text, units, MUSIC_LINE + 1);

    if (length > MUSIC_LINE) {
        unsigned word = MUSIC_LINE;

        while (word > MUSIC_LINE / 2 && units[word] != ' ') {
            word--;
        }

        length = units[word] == ' ' ? word : MUSIC_LINE;

        while (length && (units[length - 1] == ' ' || units[length - 1] == '-' || units[length - 1] == '(')) {
            length--;
        }
    }

    add_text(units, length);
}

void Display::add_field(const unsigned short *text, unsigned size)
{
    unsigned length = 0;

    while (text && length < size && text[length]) {
        length++;
    }

    add_text(text, length);
}

void Display::report(const char *state)
{
    if (state != state_) {
        state_ = state;
        log_line(state);
    }
}

// BMW's arrows have the same place and go first; so does not knowing whether
// they are on.
bool Display::navigation_guides()
{
    char *navigation = (char *)((ServiceObject)NAVIGATION.address)(0);

    if (!navigation) {
        report("display: no navigation in HmiMain");
        return true;
    }

    char *guidance = navigation + GUIDANCE_MEMBER;

    if (*(unsigned long *)guidance != GUIDANCE_VTABLE || !property_valid(guidance)) {
        report("display: not known whether the navigation guides");
        return true;
    }

    if (*(int *)(guidance + GUIDANCE_ON)) {
        report("display: left to the navigation's route");
        return true;
    }

    return false;
}

char *Display::channel()
{
    char *terminal = (char *)((ServiceObject)TERMINAL.address)(0);

    if (!terminal || *(unsigned long *)terminal != TERMINAL_TABLE + 8) {
        report("display: no terminal");
        return 0;
    }

    char *function = terminal + TERMINAL_FUNCTION;

    if (*(char **)(function + FUNCTION_OWNER) != terminal || *(int *)(terminal + TERMINAL_STATE) != CONNECTED ||
        !*(void **)(terminal + TERMINAL_LINK)) {
        report("display: terminal not connected");
        return 0;
    }

    return function;
}

// The channel is the terminal's, for the address of the display. HmiMain puts that
// into a report of a block that is not its own, too.
bool Display::send(char *channel, unsigned block, unsigned function, unsigned operation)
{
    unsigned long message[16];
    memset(message, 0, sizeof message);
    ((MessageNew)MESSAGE_NEW.address)(message, -1);
    unsigned char *head = (unsigned char *)message;
    bool good = ((MessageAddress)MESSAGE_ADDRESS.address)(channel, message, operation) != 0 && head[4] == TERMINAL_BLOCK;

    if (good) {
        head[4] = block;
        head[5] = 0;
        *(unsigned short *)(head + 6) = function;
        good = ((MessageAdd)MESSAGE_ADD_WORD.address)(message, data_[0] << 8 | data_[1]) != 0;
    }

    for (unsigned i = 2; good && i < length_; i++) {
        good = ((MessageAdd)MESSAGE_ADD_BYTE.address)(message, data_[i]) != 0;
    }

    good = good && ((MessageSend)MESSAGE_SEND.address)(channel, message) != 0;
    ((MessageDone)MESSAGE_DONE.address)(message);
    return good;
}

void Display::show_track(const char *title, const char *artist)
{
    char *terminal = usable_ && !navigation_guides() ? channel() : 0;

    if (!terminal) {
        return;
    }

    length_ = 0;
    add_word(0);
    add_byte(MUSIC_MP3);
    add_byte(++number_);
    add_line(title);
    add_line(artist);
    add_text(0, 0);

    if (!send(terminal, TERMINAL_BLOCK, SHOW_MUSIC, SET)) {
        log_line("display: music not sent, no more of it");
        usable_ = false;
        return;
    }

    char text[60];
    snprintf(text, sizeof text, "display: music %u sent, refused %u", number_, refused_count);
    log_line(text);
}

bool Display::tell_call_state(char *channel, unsigned state)
{
    length_ = 0;
    add_word(0);
    add_byte(state);
    add_byte(0);
    add_byte(IDLE);
    add_byte(0);
    return send(channel, TELEPHONE_BLOCK, CALL_STATE, STATUS);
}

void Display::show_call(const unsigned short *number, const unsigned short *name)
{
    char *terminal = usable_ ? channel() : 0;

    if (!terminal) {
        return;
    }

    length_ = 0;
    add_word(0);
    add_field(number, NUMBER_SIZE);
    add_field(name, NAME_SIZE);
    add_text(0, 0);
    add_text(0, 0);
    bool sent = send(terminal, TELEPHONE_BLOCK, CALL_INFO, STATUS) && tell_call_state(terminal, RINGS);
    log_line(sent ? "display: call shown" : "display: call not sent");
}

void Display::end_call()
{
    char *terminal = usable_ ? channel() : 0;

    if (terminal) {
        log_line(tell_call_state(terminal, IDLE) ? "display: call ended" : "display: end of the call not sent");
    }
}

}
