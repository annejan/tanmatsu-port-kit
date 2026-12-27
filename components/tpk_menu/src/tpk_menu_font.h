// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// The letters of the menu, as tpk_menu_font.c has them.
#pragma once

#include <stdint.h>

typedef struct {
    uint16_t at;       // where its pixels start in the face's bits
    uint8_t  advance;  // to the next character, in eighths of a pixel
    int8_t   x, y;     // where its box starts, from the pen and the top of the line
    uint8_t  w, h;     // its box: w * h pixels of 4 bits, the first in the high half of a byte
} tpk_glyph_t;

typedef struct {
    uint8_t            height;
    const tpk_glyph_t* glyphs;  // characters 32 to 126, then 160 to 255
    const uint8_t*     bits;
} tpk_face_t;

extern const tpk_face_t tpk_menu_face_18;
extern const tpk_face_t tpk_menu_face_22;
