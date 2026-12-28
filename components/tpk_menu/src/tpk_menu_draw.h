// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// A page of the menu as tpk_menu.c describes it and tpk_menu_draw.c draws
// it. Everything about the look is in tpk_menu_draw.c.
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "tpk_menu.h"

typedef enum {
    TPK_PART_ROW,
    TPK_PART_LESS,
    TPK_PART_MORE
} tpk_part_t;

typedef struct {
    const char*          machine;  // top bar, right
    uint32_t             accent;   // 0: the look's own
    const uint8_t*       mark;     // before the machine's name; NULL: none
    const char*          title;    // top bar, left
    // Above the rows: a question or an error, and lines of quiet text under it
    const char*          head;
    const char*          text;
    bool                 error;
    // The rows
    const tpk_row_t*     rows;
    int                  count;
    int                  first;   // the first row on the page
    int                  chosen;  // -1: none
    bool                 dense;   // a long list: lower rows, and names cut in the middle
    // The page with the keys, in place of rows
    const tpk_key_row_t* keys;
    int                  key_count;
    // The bottom bar
    tpk_device_t         device;
    bool                 hint_keys;  // there is a page with the keys: F1
    bool                 back_only;  // nothing to choose here
    const char*          note;       // in place of the keys
    bool                 note_error;
} tpk_page_t;

// Parts of a page, for a picture that has the rest of it already
#define TPK_DRAW_FRAME  1u  // everything: the ground, the top bar, a question's text, and all below
#define TPK_DRAW_BOTTOM 2u  // the bottom bar
#define TPK_DRAW_SCROLL 4u  // the scrollbar

// Draws these parts, and the rows whose bit is set in `rows`: bit 0 is the
// first row that shows. A row is drawn whole, its ground too.
void tpk_menu_draw(uint16_t* picture, const tpk_page_t* page, unsigned parts, uint32_t rows);
// How many rows a page shows: at most 32
int  tpk_menu_rows_fit(const tpk_page_t* page);
// The row at a point, and which part of it. -1: none.
int  tpk_menu_row_at(const tpk_page_t* page, int x, int y, tpk_part_t* part);

// The mouse pointer, its tip at x, y. It covers TPK_POINTER_W x TPK_POINTER_H
// pixels from there: tpk_menu.c keeps what was under it.
#define TPK_POINTER_W 12
#define TPK_POINTER_H 17
void tpk_menu_draw_pointer(uint16_t* picture, int x, int y);

#ifdef TPK_MENU_COUNT_PIXELS
extern unsigned long tpk_menu_pixels;  // written so far, for the test
#endif
