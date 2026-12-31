#include "menu.h"

#include "hmimain.h"
#include "log.h"

namespace {

using info::Code;
using info::log_line;

const Code CONNECT_BUTTON = {0x085D03DC, 0x30, 0x4C5380E4};  // void (signal, controller, handler, 0)
const Code CONNECT_STATUS = {0x085D043C, 0x30, 0x65639CC0};  // void (property, controller, handler, 0)
const Code FIRST_LISTENER = {0x081FEC78, 0x10, 0x4C1904A8};  // position (listeners)
const Code NEXT_LISTENER = {0x081FEC88, 0x18, 0x78362250};   // listener (listeners, &position)
const Code MAKE_STREAM = {0x08D633EC, 0x50, 0xFD1C739E};     // void (stream, data, length): a stream in memory
const Code END_STREAM = {0x08D63524, 0x48, 0xFB757AF9};      // void (stream)
const Code FIND_FACTORY = {0x08D63CC8, 0x60, 0x57BA9DA0};    // factory (name of the class)
const Code DRAWN_PART = {0x088F8D16, 0x16, 0x5288B1D4};      // void *(container)
const Code *const CODES[] = {&CONNECT_BUTTON, &CONNECT_STATUS, &FIRST_LISTENER, &NEXT_LISTENER,
                             &MAKE_STREAM, &END_STREAM, &FIND_FACTORY, &DRAWN_PART};

const unsigned long CONTROLLER_TABLE = 0x09194A90;
const unsigned PROPERTY_LISTENERS = 0x50;

// In the controller.
const unsigned E60_KIND = 0x78;
const unsigned CHECK_CONTROL_ROW = 0x5C, DISTANCE_ROW = 0x64, TURN_SIGNAL_ROW = 0x6C;

const unsigned long ROW_TABLE = 0x091BABF0;
const unsigned DISTANCE_NUMBER = 0x5221, TURN_SIGNAL_NUMBER = 0x5222;

// Rows the car is not coded for are not there; the menu then holds a placeholder
// with a number above this one, the same for all of them.
const unsigned LAST_NUMBER = 0xFC16;

// Slots of a row, its list, its text, a stream and a factory.
const unsigned ROW_LOAD = 4, ROW_SAVE = 5, ROW_NUMBER = 7, ROW_LIST = 8, ROW_DRAWN_PART = 48, ROW_HOLD = 55;
const unsigned LIST_ADD = 56, DRAWN_ADD = 3, STREAM_SEEK = 4, FACTORY_MAKE = 2;
const unsigned ROW_SET_VISIBLE = 23, ROW_TEXT = 56, ROW_SET_CHECKED = 63, ROW_PRESSED = 65;
const unsigned TEXT_SET_ID = 2;

// The names BMW gave these boxes in the CCC, where they stayed hidden; translated.
const unsigned long TEXT_ENTERTAINMENT = 0x20003220, TEXT_INCOMING_CALL = 0x20007798;

typedef void (*Handler)(void *controller, void *sender);
typedef void (*Connect)(void *signal, void *controller, Handler handler, int);
typedef void (*SetFlag)(void *self, int on);
typedef void *(*Get)(void *self);
typedef void (*SetId)(void *text, const unsigned long *id, int);
typedef void *(*FirstListener)(void *listeners);

struct Listener {
    void *target;
    void *object;
    Handler handler;
};

typedef Listener *(*NextListener)(void *listeners, void **position);

struct Stream {
    unsigned long table;
    unsigned char *data;
    unsigned position;
    unsigned length;
    unsigned long rest[4];
};

typedef void (*MakeStream)(Stream *stream, const void *data, unsigned length);
typedef void (*EndStream)(Stream *stream);
typedef int (*Seek)(Stream *stream, int offset, int from);
typedef void *(*FindFactory)(const char *name);
typedef unsigned (*GetNumber)(void *self);
typedef int (*Transfer)(void *row, Stream *stream);
typedef void (*Hold)(void *row, int on, int);
typedef void (*AddRow)(void *list, void *row, int place);
typedef void (*Add)(void *drawn_list, void *drawn_row);

info::Settings *settings;

unsigned long slot(void *object, unsigned number)
{
    return (*(unsigned long **)object)[number];
}

void *member(void *object, unsigned offset)
{
    return *(void **)((char *)object + offset);
}

// The tick follows when the display has answered, as with BMW's own rows.
template <info::Box box> void on_pressed(void *, void *)
{
    settings->switch_box(box, !settings->on(box));
}

// Each in the place of a row that only another kind of display has.
const struct {
    info::Box box;
    unsigned row, number;
    unsigned long text;
    Handler pressed;
} BOXES[] = {
    {info::ENTERTAINMENT, DISTANCE_ROW, DISTANCE_NUMBER, TEXT_ENTERTAINMENT, &on_pressed<info::ENTERTAINMENT>},
    {info::INCOMING_CALL, TURN_SIGNAL_ROW, TURN_SIGNAL_NUMBER, TEXT_INCOMING_CALL, &on_pressed<info::INCOMING_CALL>},
};
const unsigned BOX_COUNT = sizeof BOXES / sizeof BOXES[0];

void show_state(void *controller)
{
    for (unsigned i = 0; i < BOX_COUNT; i++) {
        void *row = member(controller, BOXES[i].row);
        ((SetFlag)slot(row, ROW_SET_CHECKED))(row, settings->on(BOXES[i].box));
    }
}

void on_status(void *controller, void *)
{
    settings->read();
    show_state(controller);
}

bool is_row(void *row)
{
    return row && *(unsigned long *)row == ROW_TABLE && ((GetNumber)slot(row, ROW_NUMBER))(row) <= LAST_NUMBER;
}

// Puts a new row into the list, the way HmiMain does it when it reads the page
// from its database (CHmiContainer::load).
void *load_row(void *list, Stream *stream)
{
    void *factory = ((FindFactory)FIND_FACTORY.address)("CHmiButton");
    void *row = factory ? ((Get)slot(factory, FACTORY_MAKE))(factory) : 0;

    if (!row || *(unsigned long *)row != ROW_TABLE) {
        return 0;
    }

    ((Hold)slot(row, ROW_HOLD))(row, 1, 0);
    ((AddRow)slot(list, LIST_ADD))(list, row, -1);
    ((Transfer)slot(row, ROW_LOAD))(row, stream);

    void *drawn_list = ((Get)DRAWN_PART.address)(list);
    void *drawn_row = ((Get)slot(row, ROW_DRAWN_PART))(row);

    if (drawn_list && drawn_row) {
        ((Add)slot(drawn_list, DRAWN_ADD))(drawn_list, drawn_row);
    }

    ((Hold)slot(row, ROW_HOLD))(row, 0, 0);
    return row;
}

void *copy_row(void *from, unsigned number)
{
    void *list = is_row(from) ? ((Get)slot(from, ROW_LIST))(from) : 0;
    void *row = 0;

    if (list) {
        Stream stream;
        ((MakeStream)MAKE_STREAM.address)(&stream, 0, 0);

        if (((Transfer)slot(from, ROW_SAVE))(from, &stream) && stream.data && stream.length > 4) {
            stream.data[0] = stream.data[1] = 0;
            stream.data[2] = number >> 8;
            stream.data[3] = number;
            ((Seek)slot(&stream, STREAM_SEEK))(&stream, 0, 0);
            row = load_row(list, &stream);
        }

        ((EndStream)END_STREAM.address)(&stream);
    }

    return row;
}

bool make_rows(void *controller)
{
    for (unsigned i = 0; i < BOX_COUNT; i++) {
        void *&row = *(void **)((char *)controller + BOXES[i].row);

        if (is_row(row)) {
            continue;
        }

        void *copy = copy_row(member(controller, CHECK_CONTROL_ROW), BOXES[i].number);

        if (!copy) {
            return false;
        }

        row = copy;
    }

    return true;
}

void add_boxes(void *controller, void *status)
{
    if (!make_rows(controller)) {
        log_line("menu: no rows for music and calls");
        settings = 0;
        return;
    }

    for (unsigned i = 0; i < BOX_COUNT; i++) {
        void *row = member(controller, BOXES[i].row);
        void *text = ((Get)slot(row, ROW_TEXT))(row);
        ((SetId)slot(text, TEXT_SET_ID))(text, &BOXES[i].text, 1);
        ((SetFlag)slot(row, ROW_SET_VISIBLE))(row, 1);
        ((Connect)CONNECT_BUTTON.address)(((Get)slot(row, ROW_PRESSED))(row), controller, BOXES[i].pressed, 0);
    }

    ((Connect)CONNECT_STATUS.address)(status, controller, &on_status, 0);
    show_state(controller);
    log_line("menu: boxes for music and calls added");
}

}

namespace info {

Menu::Menu(Settings &from) : usable_(false)
{
    settings = &from;
}

void Menu::start()
{
    usable_ = same_code(CODES, sizeof CODES / sizeof CODES[0]);
}

// The menu's page listens to the display's answers from HmiMain's start on, and
// is found there; so does our own part once the rows are made.
void Menu::add_boxes()
{
    char *status = usable_ && settings ? (char *)settings->status() : 0;

    if (!status) {
        return;
    }

    void *listeners = status + PROPERTY_LISTENERS;
    void *controller = 0;

    for (void *position = ((FirstListener)FIRST_LISTENER.address)(listeners); position;) {
        Listener *listener = ((NextListener)NEXT_LISTENER.address)(listeners, &position);

        if (listener->handler == &on_status) {
            return;
        }

        if (listener->object && *(unsigned long *)listener->object == CONTROLLER_TABLE) {
            controller = listener->object;
        }
    }

    if (controller && member(controller, E60_KIND)) {
        ::add_boxes(controller, status);
    }
}

}
