// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// Makes src/tpk_menu_font.c: the letters of the menu, as pax-gfx draws its
// font "Saira Regular" at 18 pixels (one to one) and at 22 (scaled, for the
// name in the top bar). The menu then draws them without pax-gfx.
//
// Runs on the PC, linked to pax-gfx built for the PC (make_font.sh). For each
// character it draws white on black, takes the box that has ink in it and
// writes that as 4 bits a pixel.
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "pax_gfx.h"

#define BOX 64
#define AT  16  // where the character is drawn in the box

static uint32_t  mem[BOX * BOX];
static pax_buf_t buf;

// Characters 32 to 126 and 160 to 255: slots 0 to 190
static int code_of(int slot) {
    return slot < 95 ? 32 + slot : 160 + slot - 95;
}

static void utf8_of(int code, char* out) {
    if (code < 128) {
        out[0] = (char)code;
        out[1] = 0;
    } else {
        out[0] = (char)(0xC0 | code >> 6);
        out[1] = (char)(0x80 | (code & 63));
        out[2] = 0;
    }
}

static void face(FILE* f, int size) {
    static uint8_t bits[191 * BOX * BOX / 2];
    size_t         used = 0;
    fprintf(f, "static const tpk_glyph_t glyphs_%d[191] = {\n", size);
    for (int slot = 0; slot < 191; slot++) {
        char text[4];
        utf8_of(code_of(slot), text);
        const pax_vec2f dims = pax_text_size(pax_font_saira_regular, size, text);
        pax_background(&buf, 0xFF000000);
        pax_draw_text(&buf, 0xFFFFFFFF, pax_font_saira_regular, size, AT, AT, text);
        int x0 = BOX, y0 = BOX, x1 = -1, y1 = -1;
        for (int y = 0; y < BOX; y++) {
            for (int x = 0; x < BOX; x++) {
                if ((pax_get_pixel(&buf, x, y) & 0xFF) >= 8) {
                    if (x < x0) x0 = x;
                    if (x > x1) x1 = x;
                    if (y < y0) y0 = y;
                    if (y > y1) y1 = y;
                }
            }
        }
        int w = x1 - x0 + 1, h = y1 - y0 + 1;
        if (x1 < 0) x0 = y0 = AT, w = h = 0;
        if (x0 == 0 || y0 == 0 || x1 == BOX - 1 || y1 == BOX - 1) {
            fprintf(stderr, "character %d does not fit the box\n", code_of(slot));
            exit(1);
        }
        fprintf(f, "    {%5u, %3d, %2d, %2d, %2d, %2d},  // %d\n", (unsigned)used, (int)(dims.x * 8 + 0.5f), x0 - AT,
                y0 - AT, w, h, code_of(slot));
        int n = 0;
        for (int y = y0; y < y0 + h; y++) {
            for (int x = x0; x < x0 + w; x++, n++) {
                const int v = ((pax_get_pixel(&buf, x, y) & 0xFF) + 8) / 17;  // 0 to 15
                if (n % 2 == 0) {
                    bits[used] = (uint8_t)(v << 4);
                } else {
                    bits[used++] |= (uint8_t)v;
                }
            }
        }
        if (n % 2) used++;
    }
    fprintf(f, "};\nstatic const uint8_t bits_%d[%u] = {", size, (unsigned)used);
    for (size_t i = 0; i < used; i++) {
        fprintf(f, "%s%u,", i % 24 == 0 ? "\n    " : " ", bits[i]);
    }
    fprintf(f, "\n};\n");
}

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    FILE* f = fopen(argv[1], "w");
    if (f == NULL) return 1;
    pax_buf_init(&buf, mem, BOX, BOX, PAX_BUF_32_8888ARGB);
    // The header of the file that is made, not of this one
    // REUSE-IgnoreStart
    fprintf(f,
            "// SPDX-FileCopyrightText: 2020 The Saira Project Authors (https://github.com/Omnibus-Type/Saira)\n"
            "// SPDX-FileCopyrightText: 2021-2023 Julian Scheffers\n"
            "// SPDX-License-Identifier: OFL-1.1 AND MIT\n"
            "//\n"
            "// The letters of the menu: the font Saira Regular (SIL Open Font License 1.1)\n"
            "// in the pixels that pax-gfx (robotman2412/pax-graphics, MIT) has for it at\n"
            "// 18 high, and those scaled to 22 by pax-gfx for the name in the top bar.\n"
            "// Characters 32 to 126 and 160 to 255, 4 bits a pixel.\n"
            "// Made by tools/make_font.c: do not change by hand.\n"
            "#include \"tpk_menu_font.h\"\n\n");
    // REUSE-IgnoreEnd
    face(f, 18);
    face(f, 22);
    fprintf(f,
            "\nconst tpk_face_t tpk_menu_face_18 = {18, glyphs_18, bits_18};\n"
            "const tpk_face_t tpk_menu_face_22 = {22, glyphs_22, bits_22};\n");
    fclose(f);
    return 0;
}
