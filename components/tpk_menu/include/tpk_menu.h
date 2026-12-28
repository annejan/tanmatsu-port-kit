// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// One menu for the emulators on the Tanmatsu: rows, options, a file list, a
// question, an error and a page with the keys, by keyboard, by gamepad and
// by mouse. See src/tpk_menu.c.
//
// The game stands still while a menu shows, so every call here waits for the
// player and returns what they did. The app does it, makes its rows again
// and calls again. Opening the menu is the app's own line, in the place
// where it reads its keys.
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define TPK_MENU_W 800
#define TPK_MENU_H 480

typedef struct {
    const char* label;
    const char* value;   // NULL: no value
    bool        change;  // Left and Right change it: the chosen row shows < >
    bool        quiet;   // the value says that there is nothing: "off", "(empty)"
    const char* help;    // NULL: the bottom line shows the keys
} tpk_row_t;

// A line of the page with the keys: what it does, on the badge, on a gamepad
typedef struct {
    const char* what;
    const char* badge;
    const char* pad;
} tpk_key_row_t;

typedef enum {
    TPK_CHOOSE,  // Enter, a space bar, the pad's bottom button, a click
    TPK_LEFT,    // on a row with `change`
    TPK_RIGHT,
    TPK_BACK,   // Esc, Backspace, the pad's right button, the right mouse button
    TPK_CLOSE,  // the power button, Fn+Esc, the pad's Home or Select+Start: back to the game
} tpk_did_t;

typedef enum {
    TPK_KEYS,
    TPK_PAD,
    TPK_MOUSE
} tpk_device_t;

// Kept, not copied: the app may change `machine` and `keys` between calls.
typedef struct {
    const char* machine;                    // in the top bar: "Mega Drive"
    uint16_t* (*picture)(void);             // an 800 x 480 RGB565 picture that the panel does not hold now
    void (*show)(const uint16_t* picture);  // puts it on the panel
    void (*volume)(int step);               // a volume key: +1 or -1. NULL: the keys do nothing
    void (*idle)(void);                     // while the menu waits, 100 times a second. NULL: nothing
    const tpk_key_row_t* keys;              // the page that F1 shows. NULL: none
    int                  key_count;
    const char*          root;  // the file list's top folder. NULL: "/sd"
    // The machine's own touch; without these the menu is the common blue
    // and has no mark.
    uint32_t             accent;  // 0xRRGGBB: the bar of the chosen row, the values, the scrollbar. 0: the common blue
    const uint8_t*       mark;    // before the machine's name, in the accent colour: TPK_MENU_MARK_BYTES. NULL: none
} tpk_menu_config_t;

// A mark is TPK_MENU_MARK pixels wide and high, row by row, 4 bits a pixel
// (0: nothing, 15: all of the colour), the left pixel of two in the high
// half of a byte. tools/make_mark.py writes one.
#define TPK_MENU_MARK       24
#define TPK_MENU_MARK_BYTES (TPK_MENU_MARK * TPK_MENU_MARK / 2)

void tpk_menu_init(tpk_menu_config_t* config);

// The device that opened the menu: the bottom line shows its keys. Without
// this call it is the device that was used last.
void tpk_menu_device(tpk_device_t device);

// Rows. *row is the chosen row, in and out. Up and Down go round; a key that
// is held stops at the end. In a list that is longer than the page, Left and
// Right turn a page (less one row, to keep one's place) on a row without
// `change`. Returns what the player did; TPK_BACK at once for no rows.
// A list that is longer than the page stands where it was when it is called
// again with the same `title` (the same pointer) and count, also after
// another list was shown under it.
tpk_did_t tpk_menu_list(const char* title, const tpk_row_t* rows, int count, int* row);

// The same page, drawn once, without waiting: for the moment that the card
// is busy.
void tpk_menu_list_show(const char* title, const tpk_row_t* rows, int count, int row);

// A line for the bottom of the next page, in place of the keys, until the
// player does something. `error`: in the colour for errors.
void tpk_menu_note(const char* text, bool error);

// A question: "No" and `yes`, "No" chosen. Only TPK_CHOOSE is a yes. It takes
// new presses only, and none in its first half second.
// yes NULL: an error, with one row "Back".
// text: lines under the title, "\n" between them.
tpk_did_t tpk_menu_ask(const char* title, const char* head, const char* text, const char* yes);

// The page with config->keys.
tpk_did_t tpk_menu_keys(void);

// A file from the card. `path`: where to begin, a folder or a file; the
// chosen file comes back in it (TPK_CHOOSE). Called again with the path it
// was given or gave last time, the list stands where the player left it.
// `types`: endings with a space between them, "md bin zip"; NULL: every
// file. Folders first, then by name; a letter or a digit jumps to the next
// name that starts with it.
tpk_did_t tpk_menu_pick(char* path, size_t size, const char* types);

#ifdef __cplusplus
}
#endif
