// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// One menu for the emulators on the Tanmatsu: the pages and the input.
//
// - Nothing in here touches the hardware. The keys come as the BSP's own
//   events and the gamepad as tpk_badge_hid's report, through the four
//   functions of tpk_menu_port.h, so the test on the PC (test/) runs this
//   same code.
// - Nothing in here decides how a page looks: tpk_menu_draw.c draws a
//   tpk_page_t.
// - Keys: Up and Down move and go round. Left and Right change a value, or
//   turn a page in a list. Enter or a space bar chooses. Esc or Backspace
//   goes back. The power button, or Esc with Fn, closes the menu from every
//   page. F1 shows the keys. The volume keys are the volume.
// - Gamepad: the D-pad or the left stick moves, the bottom button chooses,
//   the right button goes back, Home or Select with Start closes.
// - Mouse: the row under the pointer is the chosen one, a click chooses, the
//   wheel moves, the right button goes back.
// - A direction that is held comes again after 350 ms, then every 90 ms,
//   and from 1.2 seconds on every 35 ms. It stops at the end of a list (a
//   new press goes round) and at once when the key is let go. These are the
//   values of the Commodore 64 app's list, which the owner tried by hand.
// - Left and Right turn a page of a long list, less one row to keep one's
//   place. A letter or a digit jumps to the next name that starts with it.
// - A list keeps two rows in sight past the chosen one, and stands where it
//   was when the player comes back to it.
// - A step draws only what changed: each picture the app hands out is
//   remembered by what is in it (show()).
// - The bottom bar shows the keys of the device that was used last.

#include "tpk_menu.h"
#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include "tpk_menu_draw.h"
#include "tpk_menu_port.h"

// ---- Input -------------------------------------------------------------------

// A direction that is held: this long before it comes again, then at one
// pace, and from REPEAT_FAST_AFTER_MS on at a faster one
#define REPEAT_DELAY_MS      350
#define REPEAT_STEP_MS       90
#define REPEAT_FAST_AFTER_MS 1200
#define REPEAT_FAST_STEP_MS  35

typedef enum {
    A_NONE,
    A_UP,
    A_DOWN,
    A_LEFT,
    A_RIGHT,
    A_CHOOSE,
    A_BACK,
    A_CLOSE,
    A_KEYS,
    A_FIRST,
    A_LAST,
    A_PAGE_UP,
    A_PAGE_DOWN,
    A_LETTER,  // m.letter
    A_POINT,   // the pointer moved
    A_CLICK,
    A_WHEEL_UP,
    A_WHEEL_DOWN,
    A_REDRAW,  // something on the page changed: the volume
} act_t;

enum {
    DIR_UP     = 1,
    DIR_DOWN   = 2,
    DIR_LEFT   = 4,
    DIR_RIGHT  = 8,
    PAD_CHOOSE = 16,
    PAD_BACK   = 32,
    PAD_CLOSE  = 64
};

// How many folders deep the lists above the one that shows are remembered
#define ABOVE_MAX 8

static struct {
    tpk_menu_config_t* config;
    tpk_device_t       device;  // used last
    bool               looked;  // the input was read before
    uint32_t           looked_ms;
    uint32_t           held;      // DIR_* that a key holds
    uint32_t           pad_down;  // DIR_* and PAD_* that the pad holds
    uint32_t           pad_new;   // those that went down and were not handed out yet
    uint8_t            mouse_new;
    int                wheel;  // steps of the wheel not handed out yet
    bool               pointer;
    int                px, py;
    uint32_t           repeat_bits;   // the directions the repeat clock runs for
    uint32_t           repeat_since;  // when they went down
    uint32_t           repeat_at;
    bool               repeated;  // the direction that next_act() gave was a held key coming again
    bool               pointed;   // the chosen row is the one under the pointer: the list does not move for it
    char               letter;
    const char*        note;
    bool               note_error;
    int                first_key;        // the first row on the page: of the keys,
    int                first_file;       // of the files,
    int                file_row;         // with the row that was chosen there
    char               file_dir[300];    // in this folder,
    char               file_asked[300];  // for an app that gave this path
    char               file_gave[300];   // or got this one
    struct {
        int first, row;
    } file_above[ABOVE_MAX];  // and where the lists of the folders above it stood,
    int file_depth;           // as far as the player came down through them
} m = {.px = TPK_MENU_W / 2, .py = TPK_MENU_H / 2};

// Where each of the app's lists stood, by its title and its length: a list
// that the player comes back to from a page under it stands as it was. (One
// place for all lists moved a long page of options when the list of a row
// of it had closed.) The title is told by where it is kept, not by its text.
#define PLACES 8
static struct {
    const char* title;
    int         count;
    int         first;  // the first row on the page
} places[PLACES];
static int places_next;

static int* place_of(const char* title, int count) {
    for (int i = 0; i < PLACES; i++) {
        if (places[i].title == title && places[i].count == count) {
            return &places[i].first;
        }
    }
    int* first                = &places[places_next].first;
    places[places_next].title = title;
    places[places_next].count = count;
    places_next               = (places_next + 1) % PLACES;
    *first                    = 0;
    return first;
}

void tpk_menu_init(tpk_menu_config_t* config) {
    m.config = config;
    // No list stands anywhere yet
    m.first_key = m.first_file = m.file_row = m.file_depth = 0;
    memset(places, 0, sizeof(places));
    m.file_dir[0] = m.file_asked[0] = m.file_gave[0] = '\0';
}

void tpk_menu_device(tpk_device_t device) {
    m.device = device;
    if (device != TPK_MOUSE) {
        m.pointer = false;  // the pointer shows only while the mouse is the device
    }
}

void tpk_menu_note(const char* text, bool error) {
    m.note       = text;
    m.note_error = error;
}

// One event of the BSP's queue
static act_t from_event(const bsp_input_event_t* event) {
    if (event->type == INPUT_EVENT_TYPE_ACTION) {
        if (event->args_action.type == BSP_INPUT_ACTION_TYPE_POWER_BUTTON && event->args_action.state) {
            tpk_menu_device(TPK_KEYS);
            return A_CLOSE;
        }
        return A_NONE;
    }
    if (event->type == INPUT_EVENT_TYPE_KEYBOARD) {
        // A letter or a digit jumps in a list of files
        const unsigned char c = (unsigned char)event->args_keyboard.ascii;
        if (c < 128 && isalnum(c)) {
            tpk_menu_device(TPK_KEYS);
            m.letter = (char)c;
            return A_LETTER;
        }
        return A_NONE;
    }
    if (event->type != INPUT_EVENT_TYPE_NAVIGATION) {
        return A_NONE;
    }
    const bsp_input_event_args_navigation_t* nav = &event->args_navigation;
    uint32_t                                 dir = 0;
    act_t                                    act = A_NONE;
    switch (nav->key) {
        case BSP_INPUT_NAVIGATION_KEY_UP:
            dir = DIR_UP, act = A_UP;
            break;
        case BSP_INPUT_NAVIGATION_KEY_DOWN:
            dir = DIR_DOWN, act = A_DOWN;
            break;
        case BSP_INPUT_NAVIGATION_KEY_LEFT:
            dir = DIR_LEFT, act = A_LEFT;
            break;
        case BSP_INPUT_NAVIGATION_KEY_RIGHT:
            dir = DIR_RIGHT, act = A_RIGHT;
            break;
        case BSP_INPUT_NAVIGATION_KEY_RETURN:
        case BSP_INPUT_NAVIGATION_KEY_SPACE_L:
        case BSP_INPUT_NAVIGATION_KEY_SPACE_M:
        case BSP_INPUT_NAVIGATION_KEY_SPACE_R:
            act = A_CHOOSE;
            break;
        case BSP_INPUT_NAVIGATION_KEY_ESC:
            act = (nav->modifiers & BSP_INPUT_MODIFIER_FUNCTION) ? A_CLOSE : A_BACK;
            break;
        case BSP_INPUT_NAVIGATION_KEY_BACKSPACE:
            act = A_BACK;
            break;
        case BSP_INPUT_NAVIGATION_KEY_F1:
            act = A_KEYS;
            break;
        case BSP_INPUT_NAVIGATION_KEY_HOME:
            act = A_FIRST;
            break;
        case BSP_INPUT_NAVIGATION_KEY_END:
            act = A_LAST;
            break;
        case BSP_INPUT_NAVIGATION_KEY_PGUP:
            act = A_PAGE_UP;
            break;
        case BSP_INPUT_NAVIGATION_KEY_PGDN:
            act = A_PAGE_DOWN;
            break;
        case BSP_INPUT_NAVIGATION_KEY_VOLUME_UP:
        case BSP_INPUT_NAVIGATION_KEY_VOLUME_DOWN:
            if (nav->state && m.config->volume != NULL) {
                m.config->volume(nav->key == BSP_INPUT_NAVIGATION_KEY_VOLUME_UP ? 1 : -1);
                return A_REDRAW;
            }
            return A_NONE;
        default:
            return A_NONE;
    }
    if (!nav->state) {
        m.held &= ~dir;
        return A_NONE;
    }
    m.held |= dir;
    tpk_menu_device(TPK_KEYS);
    return act;
}

// The gamepad as it is now
static uint32_t pad_bits(const tpk_menu_usb_t* usb) {
    if (!usb->pad || !usb->report.valid) {
        return 0;
    }
    const gamepad_report_t* pad  = &usb->report;
    uint32_t                bits = 0;
    if (pad->buttons.up || pad->ly < 64) bits |= DIR_UP;
    if (pad->buttons.down || pad->ly > 192) bits |= DIR_DOWN;
    if (pad->buttons.left || pad->lx < 64) bits |= DIR_LEFT;
    if (pad->buttons.right || pad->lx > 192) bits |= DIR_RIGHT;
    if (pad->buttons.a) bits |= PAD_CHOOSE;  // the bottom button
    if (pad->buttons.b) bits |= PAD_BACK;    // the right one
    if (pad->buttons.home || (pad->buttons.start && pad->buttons.select)) bits |= PAD_CLOSE;
    return bits;
}

// What the player did, one thing at a call. A_NONE: nothing, after a wait
// of about 10 ms.
static act_t next_act(void) {
    const uint32_t now   = tpk_menu_port_ms();
    // The menu was away for a while, or opens: what is down now is not a
    // press, and how far the mouse went meanwhile is not a move.
    const bool     fresh = !m.looked || now - m.looked_ms > 250;
    m.looked             = true;
    m.looked_ms          = now;
    m.repeated           = false;
    if (fresh) {
        m.held = m.pad_new = m.repeat_bits = 0;
        m.mouse_new                        = 0;
        m.wheel                            = 0;
    }

    // On such a look the pad and the mouse are read before a key can end
    // the look: else the next look, which is not a first one, would take a
    // button that is still held from the game for a press, and the mouse's
    // way since the last menu for a move.
    tpk_menu_usb_t usb;
    if (fresh) {
        tpk_menu_port_usb(&usb);
        m.pad_down = pad_bits(&usb);
    }

    bsp_input_event_t event;
    while (tpk_menu_port_event(&event)) {
        const act_t act = from_event(&event);
        if (act != A_NONE) {
            return act;
        }
    }

    if (!fresh) {
        tpk_menu_port_usb(&usb);
    }
    const uint32_t pad = pad_bits(&usb);
    if (!fresh) {
        m.pad_new   |= pad & ~m.pad_down;
        m.mouse_new |= usb.pressed;
        m.wheel     += usb.wheel;
    }
    m.pad_down = pad;
    if (!fresh && (usb.dx != 0 || usb.dy != 0)) {
        m.px += usb.dx;
        m.py += usb.dy;
        if (m.px < 0) m.px = 0;
        if (m.py < 0) m.py = 0;
        if (m.px > TPK_MENU_W - 1) m.px = TPK_MENU_W - 1;
        if (m.py > TPK_MENU_H - 1) m.py = TPK_MENU_H - 1;
        m.device  = TPK_MOUSE;
        m.pointer = true;
        return A_POINT;
    }
    if (m.mouse_new != 0) {
        const bool left  = (m.mouse_new & 1) != 0;
        m.mouse_new     &= left ? ~1 : ~2;
        m.device         = TPK_MOUSE;
        // A click with no pointer on the screen chooses nothing: nobody saw
        // where it would land (the menu's last row, after a wheel click
        // opened it). It shows the pointer and the row under it.
        const bool blind = left && !m.pointer;
        m.pointer        = true;
        return !left ? A_BACK : blind ? A_POINT : A_CLICK;
    }
    if (m.wheel != 0) {
        const bool up  = m.wheel > 0;
        m.wheel       += up ? -1 : 1;
        m.device       = TPK_MOUSE;
        return up ? A_WHEEL_UP : A_WHEEL_DOWN;
    }
    if (m.pad_new != 0) {
        static const struct {
            uint32_t bit;
            act_t    act;
        } order[] = {{PAD_CLOSE, A_CLOSE}, {PAD_BACK, A_BACK}, {PAD_CHOOSE, A_CHOOSE}, {DIR_UP, A_UP},
                     {DIR_DOWN, A_DOWN},   {DIR_LEFT, A_LEFT}, {DIR_RIGHT, A_RIGHT}};
        tpk_menu_device(TPK_PAD);
        if (m.pad_new & PAD_CLOSE) {
            m.pad_new = 0;  // Select and Start together are for closing, not for something on the page
            return A_CLOSE;
        }
        for (size_t i = 0; i < sizeof(order) / sizeof(order[0]); i++) {
            if (m.pad_new & order[i].bit) {
                m.pad_new &= ~order[i].bit;
                return order[i].act;
            }
        }
        m.pad_new = 0;
    }

    // A direction that is held comes again. The next time is counted from
    // the time this one was due, so the pace holds between two looks of
    // 10 ms; one that comes more than a step late is not made up for, so
    // however slow the drawing is, letting go leaves nothing to come.
    const uint32_t held = m.held | (m.pad_down & (DIR_UP | DIR_DOWN | DIR_LEFT | DIR_RIGHT));
    if (held == 0 || held != m.repeat_bits) {
        m.repeat_bits  = held;
        m.repeat_since = now;
        m.repeat_at    = now + REPEAT_DELAY_MS;
    } else if ((int32_t)(now - m.repeat_at) >= 0) {
        const uint32_t step  = now - m.repeat_since >= REPEAT_FAST_AFTER_MS ? REPEAT_FAST_STEP_MS : REPEAT_STEP_MS;
        m.repeat_at         += step;
        if ((int32_t)(now - m.repeat_at) >= 0) {
            m.repeat_at = now + step;
        }
        m.repeated = true;
        return (held & DIR_UP) ? A_UP : (held & DIR_DOWN) ? A_DOWN : (held & DIR_LEFT) ? A_LEFT : A_RIGHT;
    }

    if (m.config->idle != NULL) {
        m.config->idle();
    }
    tpk_menu_port_wait();
    return A_NONE;
}

// ---- Pages -------------------------------------------------------------------

// What a picture has in it. The app hands out two or three pictures in
// turn (the panel holds one), so each is remembered by itself, and a new
// page is drawn into it as the difference: a step in a list is two rows.
#define MAX_PICTURES 4
#define MAX_SLOTS    32
typedef struct {
    const uint16_t* picture;
    bool            known;
    uint32_t        frame, bottom, scroll;
    uint32_t        slot[MAX_SLOTS];
    bool            pointer;  // the pointer is in it, at px, py, over `under`
    int             px, py;
    uint16_t        under[TPK_POINTER_W * TPK_POINTER_H];
} holds_t;
static holds_t holds[MAX_PICTURES];
static int     holds_next;

static uint32_t sum_text(uint32_t sum, const char* text) {
    for (const char* c = text != NULL ? text : "\x01"; *c != '\0'; c++) {
        sum = (sum ^ (unsigned char)*c) * 16777619u;
    }
    return (sum ^ 0xFF) * 16777619u;
}

static uint32_t sum_int(uint32_t sum, int value) {
    return (sum ^ (uint32_t)value) * 16777619u;
}

// The pointer's pixels, to or from a picture
static void pointer_pixels(uint16_t* picture, holds_t* h, bool save) {
    for (int j = 0; j < TPK_POINTER_H; j++) {
        for (int i = 0; i < TPK_POINTER_W; i++) {
            const int x = h->px + i, y = h->py + j;
            if (x >= TPK_MENU_W || y >= TPK_MENU_H) continue;
            if (save)
                h->under[j * TPK_POINTER_W + i] = picture[y * TPK_MENU_W + x];
            else
                picture[y * TPK_MENU_W + x] = h->under[j * TPK_POINTER_W + i];
        }
    }
}

static void show(tpk_page_t* page) {
    page->machine    = m.config->machine;
    page->accent     = m.config->accent;
    page->mark       = m.config->mark;
    page->device     = m.device;
    page->hint_keys  = m.config->keys != NULL;
    page->note       = m.note;
    page->note_error = m.note_error;

    // What this page is, part by part
    const int   fit   = tpk_menu_rows_fit(page) < MAX_SLOTS ? tpk_menu_rows_fit(page) : MAX_SLOTS;
    const int   count = page->keys != NULL ? page->key_count : page->count;
    const char* help =
        page->rows != NULL && page->chosen >= 0 && page->chosen < page->count ? page->rows[page->chosen].help : NULL;
    uint32_t frame =
        sum_text(sum_text(sum_text(sum_text(2166136261u, page->machine), page->title), page->head), page->text);
    frame =
        sum_int(sum_int(sum_int(sum_int(sum_int(frame, page->error), page->dense), page->keys != NULL), count), fit);
    frame                 = sum_int(sum_int(frame, (int)page->accent), page->mark != NULL);
    const uint32_t bottom = sum_int(
        sum_int(sum_int(sum_int(sum_text(sum_text(2166136261u, page->note), help), page->note_error), page->device),
                page->hint_keys),
        page->back_only);
    const uint32_t scroll = sum_int(sum_int(2166136261u, page->first), count);
    uint32_t       slot[MAX_SLOTS];
    for (int at = 0; at < fit; at++) {
        const int index = page->first + at;
        slot[at]        = 2166136261u;
        if (index >= count) continue;
        if (page->keys != NULL) {
            slot[at] = sum_text(sum_text(sum_text(slot[at], page->keys[index].what), page->keys[index].badge),
                                page->keys[index].pad);
        } else {
            const tpk_row_t* row = &page->rows[index];
            slot[at]             = sum_text(sum_text(slot[at], row->label), row->value);
            slot[at]             = sum_int(sum_int(sum_int(slot[at], row->change), row->quiet), index == page->chosen);
        }
    }

    // The menu was away: the app may have used the pictures for something else
    if (!m.looked || tpk_menu_port_ms() - m.looked_ms > 250) {
        memset(holds, 0, sizeof(holds));
    }
    uint16_t* picture = m.config->picture();
    holds_t*  h       = NULL;
    for (int i = 0; i < MAX_PICTURES; i++) {
        if (holds[i].picture == picture) h = &holds[i];
    }
    if (h == NULL) {
        h          = &holds[holds_next];
        holds_next = (holds_next + 1) % MAX_PICTURES;
        memset(h, 0, sizeof(*h));
        h->picture = picture;
    }

    if (h->known && h->pointer) {
        pointer_pixels(picture, h, false);  // off, before anything is drawn under it
    }
    unsigned parts = 0;
    uint32_t rows  = 0;
    if (!h->known || h->frame != frame) {
        parts = TPK_DRAW_FRAME;
    } else {
        if (h->bottom != bottom) parts |= TPK_DRAW_BOTTOM;
        if (h->scroll != scroll) parts |= TPK_DRAW_SCROLL;
        for (int at = 0; at < fit; at++) {
            if (h->slot[at] != slot[at]) rows |= 1u << at;
        }
    }
    tpk_menu_draw(picture, page, parts, rows);
    h->known  = true;
    h->frame  = frame;
    h->bottom = bottom;
    h->scroll = scroll;
    memcpy(h->slot, slot, sizeof(slot));
    h->pointer = m.pointer;
    if (m.pointer) {
        h->px = m.px;
        h->py = m.py;
        pointer_pixels(picture, h, true);
        tpk_menu_draw_pointer(picture, m.px, m.py);
    }
#ifdef TPK_MENU_CHECK_DRAW
    {
        // For the test: the picture is what drawing all of the page gives
        static uint16_t whole[TPK_MENU_W * TPK_MENU_H];
#ifdef TPK_MENU_COUNT_PIXELS
        const unsigned long counted = tpk_menu_pixels;
#endif
        tpk_menu_draw(whole, page, TPK_DRAW_FRAME, 0);
        if (m.pointer) tpk_menu_draw_pointer(whole, m.px, m.py);
#ifdef TPK_MENU_COUNT_PIXELS
        tpk_menu_pixels = counted;  // this draw is the test's, not the menu's
#endif
        if (memcmp(whole, picture, sizeof(whole)) != 0) {
            printf("FAILED: a picture drawn in parts is not the whole page (%s)\n", page->title);
            abort();
        }
    }
#endif
    m.config->show(picture);
}

// The first row of a page, moved as little as shows the chosen row with two
// rows past it in sight (three on a page of 16 rows or more, fewer on a very
// short one). A row that the pointer chose is in sight already: the list
// stays as it is under the pointer.
static int first_for(const tpk_page_t* page, int first, int count, int row) {
    const int fit     = tpk_menu_rows_fit(page);
    const int wide    = fit >= 16 ? 3 : 2;
    const int context = m.pointed ? 0 : wide < (fit - 1) / 2 ? wide : (fit - 1) / 2;
    if (row >= 0 && row < first + context) first = row - context;
    if (row > first + fit - 1 - context) first = row - fit + 1 + context;
    if (first > count - fit) first = count - fit;
    return first < 0 ? 0 : first;
}

// A note stays until the player does something
static void done_something(act_t act, bool* draw) {
    if (act == A_NONE || act == A_POINT || act == A_REDRAW) {
        return;
    }
    m.pointed = false;
    if (m.note != NULL) {
        m.note = NULL;
        *draw  = true;
    }
}

// What the moving keys do to the chosen row of `count`. Up and Down go
// round, but a key that is held stops at the end. A page is the rows that
// show less one, and the list moves with it (*first; first_for() keeps it
// inside the list), so the chosen row keeps its place on the page. True:
// the row moved.
static bool move_row(act_t act, int* row, int* first, int count, int fit) {
    const int before = *row;
    const int page   = fit > 1 ? fit - 1 : 1;
    switch (act) {
        case A_UP:
            *row = *row > 0 ? *row - 1 : m.repeated ? 0 : count - 1;
            break;
        case A_DOWN:
            *row = *row < count - 1 ? *row + 1 : m.repeated ? count - 1 : 0;
            break;
        case A_LEFT:
        case A_PAGE_UP:
            *row    = *row - page < 0 ? 0 : *row - page;
            *first -= page;
            break;
        case A_RIGHT:
        case A_PAGE_DOWN:
            *row    = *row + page > count - 1 ? count - 1 : *row + page;
            *first += page;
            break;
        case A_FIRST:
            *row = 0;
            break;
        case A_LAST:
            *row = count - 1;
            break;
        case A_WHEEL_UP:
            *row = *row > 0 ? *row - 1 : 0;
            break;
        case A_WHEEL_DOWN:
            *row = *row < count - 1 ? *row + 1 : count - 1;
            break;
        default:
            break;
    }
    return *row != before;
}

// The next row after `row`, round the end, whose name starts with the letter
static bool jump_to_letter(const tpk_row_t* rows, int count, int* row) {
    for (int i = 1; i <= count; i++) {
        const int at = (*row + i) % count;
        if (tolower((unsigned char)rows[at].label[0]) == tolower((unsigned char)m.letter)) {
            const bool moved = at != *row;
            *row             = at;
            return moved;
        }
    }
    return false;
}

void tpk_menu_list_show(const char* title, const tpk_row_t* rows, int count, int row) {
    tpk_page_t page = {.title = title, .rows = rows, .count = count, .chosen = row};
    int* first = place_of(title, count);
    page.first = *first = first_for(&page, *first, count, row);
    show(&page);
}

tpk_did_t tpk_menu_list(const char* title, const tpk_row_t* rows, int count, int* row) {
    tpk_page_t page = {.title = title, .rows = rows, .count = count};
    if (count <= 0) {
        return TPK_BACK;  // nothing to choose
    }
    if (*row < 0 || *row >= count) {
        *row = 0;
    }
    int* first = place_of(title, count);
    bool draw  = true;
    for (;;) {
        if (draw) {
            page.chosen = *row;
            page.first = *first = first_for(&page, *first, count, *row);
            show(&page);
            draw = false;
        }
        const act_t act = next_act();
        done_something(act, &draw);
        tpk_part_t part;
        switch (act) {
            case A_NONE:
                break;
            case A_LEFT:
            case A_RIGHT:
                if (rows[*row].change) {
                    return act == A_LEFT ? TPK_LEFT : TPK_RIGHT;
                }
                if (count > tpk_menu_rows_fit(&page)) {
                    draw |= move_row(act, row, first, count, tpk_menu_rows_fit(&page));
                }
                break;
            case A_CHOOSE:
                return TPK_CHOOSE;
            case A_BACK:
                return TPK_BACK;
            case A_CLOSE:
                return TPK_CLOSE;
            case A_KEYS:
                if (m.config->keys != NULL) {
                    if (tpk_menu_keys() == TPK_CLOSE) {
                        return TPK_CLOSE;
                    }
                    draw = true;
                }
                break;
            case A_POINT: {
                const int at = tpk_menu_row_at(&page, m.px, m.py, &part);
                if (at >= 0) {
                    *row      = at;
                    m.pointed = true;
                }
                draw = true;
                break;
            }
            case A_CLICK: {
                const int at = tpk_menu_row_at(&page, m.px, m.py, &part);
                if (at >= 0) {
                    *row = at;
                    // Still the row under the pointer: when the app shows
                    // this list again with the value changed, it must not
                    // move, or the next click is on another row
                    m.pointed = true;
                    return part == TPK_PART_LESS ? TPK_LEFT : part == TPK_PART_MORE ? TPK_RIGHT : TPK_CHOOSE;
                }
                break;
            }
            case A_LETTER:
                draw |= jump_to_letter(rows, count, row);
                break;
            case A_REDRAW:
                draw = true;
                break;
            default:
                draw |= move_row(act, row, first, count, tpk_menu_rows_fit(&page));
                break;
        }
    }
}

tpk_did_t tpk_menu_ask(const char* title, const char* head, const char* text, const char* yes) {
    const tpk_row_t rows[2] = {{.label = yes != NULL ? "No" : "Back"}, {.label = yes}};
    const int       count   = yes != NULL ? 2 : 1;
    tpk_page_t page = {.title = title, .head = head, .text = text, .error = yes == NULL, .rows = rows, .count = count};
    int        row  = 0;  // "No"
    tpk_did_t  did  = TPK_BACK;
    show(&page);
    // No press in the first half second: a key that was going down for
    // something else is not an answer. (A key that is held moves nothing
    // here either: it stops at the end of a list, and this one has two rows.)
    const uint32_t t0 = tpk_menu_port_ms();
    while (tpk_menu_port_ms() - t0 < 500) {
        next_act();
    }
    bool draw = true;
    for (;;) {
        if (draw) {
            page.chosen = row;
            show(&page);
            draw = false;
        }
        const act_t act = next_act();
        done_something(act, &draw);
        tpk_part_t part;
        if (act == A_CHOOSE || act == A_BACK || act == A_CLOSE) {
            did = act == A_CLOSE ? TPK_CLOSE : act == A_CHOOSE && row == 1 ? TPK_CHOOSE : TPK_BACK;
            break;
        }
        if (act == A_POINT || act == A_CLICK) {
            const int at = tpk_menu_row_at(&page, m.px, m.py, &part);
            if (at >= 0) row = at;
            draw = true;
            if (act == A_CLICK && at >= 0) {
                did = row == 1 ? TPK_CHOOSE : TPK_BACK;
                break;
            }
        } else if (act == A_UP || act == A_DOWN || act == A_WHEEL_UP || act == A_WHEEL_DOWN) {
            int first  = 0;  // both rows show
            draw      |= move_row(act, &row, &first, count, count);
        } else if (act == A_REDRAW) {
            draw = true;
        }
    }
    return did;
}

tpk_did_t tpk_menu_keys(void) {
    tpk_page_t page = {
        .title = "Keys", .keys = m.config->keys, .key_count = m.config->key_count, .chosen = -1, .back_only = true};
    const int fit   = tpk_menu_rows_fit(&page);
    const int last  = page.key_count > fit ? page.key_count - fit : 0;
    int       first = m.first_key > last ? last : m.first_key;
    bool      draw  = true;
    for (;;) {
        if (draw) {
            page.first = m.first_key = first;
            show(&page);
            draw = false;
        }
        const act_t act = next_act();
        done_something(act, &draw);
        if (act == A_CLOSE) {
            return TPK_CLOSE;
        }
        if (act == A_CHOOSE || act == A_BACK || act == A_KEYS || act == A_CLICK) {
            return TPK_BACK;
        }
        // The page moves, a row at a time or a page at a time
        const int before = first;
        if (act == A_UP || act == A_WHEEL_UP) first--;
        if (act == A_DOWN || act == A_WHEEL_DOWN) first++;
        if (act == A_LEFT || act == A_PAGE_UP) first -= fit > 1 ? fit - 1 : 1;
        if (act == A_RIGHT || act == A_PAGE_DOWN) first += fit > 1 ? fit - 1 : 1;
        if (act == A_FIRST) first = 0;
        if (act == A_LAST) first = last;
        if (first < 0) first = 0;
        if (first > last) first = last;
        draw |= first != before || act == A_POINT || act == A_REDRAW;
    }
}

// ---- Files -------------------------------------------------------------------

#define PATH_MAX_LEN 300

// The names of a folder: ".." first, then folders (with a "/" at their end),
// then files, each group by name.
typedef struct {
    char*      text;  // the names, one after the other
    size_t     used, room;
    tpk_row_t* rows;  // .label is a place in `text`, kept as an offset until the list is whole
    int        count, row_room;
} names_t;

static void names_free(names_t* n) {
    free(n->text);
    free(n->rows);
    memset(n, 0, sizeof(*n));
}

static bool names_add(names_t* n, const char* name, bool folder) {
    const size_t len = strlen(name) + (folder ? 2 : 1);
    if (n->used + len > n->room) {
        const size_t room = n->room * 2 + len + 4096;
        char*        text = realloc(n->text, room);
        if (text == NULL) return false;
        n->text = text;
        n->room = room;
    }
    if (n->count == n->row_room) {
        const int  room = n->row_room * 2 + 64;
        tpk_row_t* rows = realloc(n->rows, (size_t)room * sizeof(tpk_row_t));
        if (rows == NULL) return false;
        n->rows     = rows;
        n->row_room = room;
    }
    memset(&n->rows[n->count], 0, sizeof(tpk_row_t));
    n->rows[n->count++].label = (const char*)n->used;
    memcpy(n->text + n->used, name, len - 1);
    if (folder) n->text[n->used + len - 2] = '/';
    n->text[n->used + len - 1]  = '\0';
    n->used                    += len;
    return true;
}

static bool is_folder(const char* name) {
    const size_t len = strlen(name);
    return len > 0 && name[len - 1] == '/';
}

static int by_name(const void* a, const void* b) {
    const char* x = ((const tpk_row_t*)a)->label;
    const char* y = ((const tpk_row_t*)b)->label;
    const int   p = strcmp(x, "../") == 0, q = strcmp(y, "../") == 0;
    if (p != q) return q - p;
    if (is_folder(x) != is_folder(y)) return (int)is_folder(y) - (int)is_folder(x);
    const int c = strcasecmp(x, y);
    return c != 0 ? c : strcmp(x, y);
}

// Does a file's name end in one of `types` ("md bin zip")? NULL: every file.
static bool has_type(const char* name, const char* types) {
    if (types == NULL) {
        return true;
    }
    const char* dot = strrchr(name, '.');
    if (dot == NULL || dot == name) {
        return false;
    }
    const size_t len = strlen(dot + 1);
    for (const char* t = types; *t != '\0';) {
        const size_t n = strcspn(t, " ");
        if (n == len && strncasecmp(t, dot + 1, n) == 0) {
            return true;
        }
        t += n + strspn(t + n, " ");
    }
    return false;
}

// False: the folder cannot be read
static bool read_folder(const char* dir, const char* types, bool with_parent, names_t* n) {
    names_free(n);
    DIR* d = opendir(dir);
    if (d == NULL) {
        return false;
    }
    if (with_parent) {
        names_add(n, "..", true);
    }
    struct dirent* entry;
    int            seen = 0;
    while ((entry = readdir(d)) != NULL) {
        if (++seen % 64 == 0 && m.config->idle != NULL) {
            m.config->idle();
        }
        if (entry->d_name[0] == '.') {
            continue;
        }
        bool folder = entry->d_type == DT_DIR;
        if (entry->d_type != DT_DIR && entry->d_type != DT_REG) {
            char        path[PATH_MAX_LEN + 260];
            struct stat st;
            snprintf(path, sizeof(path), "%s/%s", dir, entry->d_name);
            if (stat(path, &st) != 0) continue;
            folder = S_ISDIR(st.st_mode);
        }
        if (!folder && !has_type(entry->d_name, types)) {
            continue;
        }
        if (!names_add(n, entry->d_name, folder)) {
            break;  // no memory: the list is as long as it got
        }
    }
    closedir(d);
    for (int i = 0; i < n->count; i++) {
        n->rows[i].label = n->text + (size_t)n->rows[i].label;
    }
    qsort(n->rows, (size_t)n->count, sizeof(tpk_row_t), by_name);
    if (n->count > 0 && strcmp(n->rows[0].label, "../") == 0) {
        n->rows[0].label = "..";
    }
    return true;
}

// Takes the last part off a path and returns it; the path is the folder then
static const char* to_parent(char* dir) {
    char* slash = strrchr(dir, '/');
    if (slash == NULL || slash == dir) {
        return "";
    }
    *slash = '\0';
    return slash + 1;
}

tpk_did_t tpk_menu_pick(char* path, size_t size, const char* types) {
    const char*  root     = m.config->root != NULL ? m.config->root : "/sd";
    const size_t root_len = strlen(root);
    char         dir[PATH_MAX_LEN];
    char         want[260] = "";  // the name to choose in the folder
    struct stat  st;
    // Where to begin. The app comes back with the path it gave or got last
    // time: the list stands where the player left it. Else: `path` when it
    // is a folder, or the folder it is in, with the file chosen.
    if (m.file_dir[0] != '\0' && (strcmp(path, m.file_asked) == 0 || strcmp(path, m.file_gave) == 0)) {
        snprintf(dir, sizeof(dir), "%s", m.file_dir);
    } else {
        snprintf(dir, sizeof(dir), "%s", path);
        if (stat(dir, &st) != 0 || !S_ISDIR(st.st_mode)) {
            snprintf(want, sizeof(want), "%s", to_parent(dir));
        }
    }
    snprintf(m.file_asked, sizeof(m.file_asked), "%s", path);
    names_t   names = {0};
    tpk_did_t did   = TPK_BACK;
    bool      up    = false;  // the player came up out of a folder
    if (strcmp(dir, m.file_dir) != 0) {
        m.file_depth = 0;  // another place than last time
    }
    for (;;) {
        // A folder that is not there, or not on the card: the one above it
        const bool inside = strncmp(dir, root, root_len) == 0 && (dir[root_len] == '\0' || dir[root_len] == '/');
        if (!inside) {
            snprintf(dir, sizeof(dir), "%s", root);
            want[0] = '\0';
        }
        const bool top = dir[root_len] == '\0';
        if (!read_folder(dir, types, !top, &names)) {
            if (top) {
                tpk_menu_note("The card cannot be read", true);
            } else {
                snprintf(want, sizeof(want), "%s/", to_parent(dir));
                continue;
            }
        }
        // The row to choose: the name that was asked for; else, in the folder
        // the player was in last, the row that was chosen there
        int row = -1;
        for (int i = 0; i < names.count; i++) {
            if (strcmp(names.rows[i].label, want) == 0) row = i;
        }
        const bool same = strcmp(dir, m.file_dir) == 0;
        if (row < 0) {
            row = same && m.file_row < names.count ? m.file_row : 0;
        }
        if (up && m.file_depth > 0 && m.file_above[m.file_depth - 1].row == row) {
            m.first_file = m.file_above[--m.file_depth].first;  // as the player left it
        } else if (!same || row != m.file_row) {
            m.first_file = row - 3;  // a new place: the chosen row near the top
            if (up) m.file_depth = 0;
        }
        up = false;
        snprintf(m.file_dir, sizeof(m.file_dir), "%s", dir);
        if (names.count == (top ? 0 : 1) && m.note == NULL) {
            tpk_menu_note("No files here", false);
        }
        // The page's name: the folder, from the card's own name on ("/sd/roms")
        const char* card = strrchr(root, '/');
        tpk_page_t  page = {
            .title = dir + (card != NULL ? card - root : 0), .rows = names.rows, .count = names.count, .dense = true};
        const int fit  = tpk_menu_rows_fit(&page);
        bool      draw = true, leave = false;
        while (!leave) {
            if (draw) {
                page.chosen = names.count > 0 ? row : -1;
                page.first = m.first_file = first_for(&page, m.first_file, names.count, row);
                m.file_row                = row;
                show(&page);
                draw = false;
            }
            act_t act = next_act();
            done_something(act, &draw);
            tpk_part_t part;
            if (act == A_CLOSE || act == A_BACK) {
                did = act == A_CLOSE ? TPK_CLOSE : TPK_BACK;
                names_free(&names);
                return did;
            }
            if (act == A_REDRAW) {
                draw = true;
            }
            if (act == A_KEYS && m.config->keys != NULL) {
                if (tpk_menu_keys() == TPK_CLOSE) {
                    names_free(&names);
                    return TPK_CLOSE;
                }
                draw = true;
            }
            if (names.count == 0) {
                continue;
            }
            if (act == A_POINT || act == A_CLICK) {
                const int at = tpk_menu_row_at(&page, m.px, m.py, &part);
                if (at >= 0) {
                    row       = at;
                    m.pointed = true;
                }
                draw = true;
                if (act == A_CLICK && at >= 0) act = A_CHOOSE;
            }
            if (act == A_LETTER) {
                draw |= jump_to_letter(names.rows, names.count, &row);
            }
            if (act == A_CHOOSE) {
                const char* name = names.rows[row].label;
                if (strcmp(name, "..") == 0) {
                    snprintf(want, sizeof(want), "%s/", to_parent(dir));
                    leave = up = true;
                } else if (is_folder(name)) {
                    const size_t len = strlen(dir);
                    if (len + strlen(name) + 1 < sizeof(dir)) {
                        snprintf(dir + len, sizeof(dir) - len, "/%.*s", (int)strlen(name) - 1, name);
                        want[0] = '\0';
                        leave   = true;
                        // Where this list stands, for the way back up. Deeper
                        // than the table: the top one is forgotten.
                        if (m.file_depth == ABOVE_MAX) {
                            memmove(&m.file_above[0], &m.file_above[1], (ABOVE_MAX - 1) * sizeof(m.file_above[0]));
                            m.file_depth--;
                        }
                        m.file_above[m.file_depth].first = m.first_file;
                        m.file_above[m.file_depth].row   = row;
                        m.file_depth++;
                    } else {
                        tpk_menu_note("The names of these folders are too long together", true);
                        draw = true;
                    }
                } else if (strlen(dir) + strlen(name) + 2 <= size) {
                    snprintf(path, size, "%s/%s", dir, name);
                    snprintf(m.file_gave, sizeof(m.file_gave), "%s", path);
                    names_free(&names);
                    return TPK_CHOOSE;
                } else {
                    tpk_menu_note("This name is too long", true);
                    draw = true;
                }
            } else {
                draw |= move_row(act, &row, &m.first_file, names.count, fit);
            }
        }
    }
}
