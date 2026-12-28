// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// The look of the menu: everything that decides how a page looks is in this
// file, and the colours and measurements are in the table `look` below. To
// change the look, change the table; for another look altogether, write this
// file again: tpk_menu.c asks only the five functions of tpk_menu_draw.h.
//
// The look is that of the menu of the Commodore 64 app
// (badgeteam/tanmatsu-c64): a top bar with the page's name, rows on a dark
// ground, the chosen row a little lighter with a blue bar at its left edge,
// values in a column of their own, a thin scrollbar, and a bottom bar that
// says what the keys do. Its colours and measurements are used here; its
// code is not. The letters are Saira Regular (tpk_menu_font.c).
//
// An app may give its machine one colour in place of the blue, and one small
// mark before the machine's name (tpk_menu_config_t). Everything else is the
// same in every app.

#include "tpk_menu_draw.h"
#include <string.h>
#include "tpk_menu_font.h"
#include "tpk_menu_icon.h"

#define W TPK_MENU_W
#define H TPK_MENU_H

// ---- The look ----------------------------------------------------------------

static const struct {
    // Colours, 0xRRGGBB
    uint32_t          ground, bar, raised, hairline, text, quiet, accent, danger;
    // Measurements, in pixels
    int               top_h;         // the top bar
    int               hint_h;        // the bottom bar
    int               side;          // room at the left and the right
    int               row_h;         // a row
    int               row_roomy;     // a row on a page with few rows
    int               roomy_rows;    // "few": up to this many
    int               row_dense;     // a row of a long list: files, keys
    int               chosen_w;      // the bar at the left of the chosen row
    int               value_x;       // where the values start
    int               scroll_w;      // the scrollbar
    int               scroll_inset;  // and its room to the edges
    int               head_top;      // a question: room above it
    int               text_line;     // and from line to line of the text under it
    int               keys_badge_x;  // the page with the keys: the second
    int               keys_pad_x;    // and the third column
    int               mark_gap;      // from the machine's mark to its name
    const tpk_face_t* body;          // rows, values, the bottom bar
    const tpk_face_t* title;         // the top bar, a question
} look = {
    .ground   = 0x0F1115,
    .bar      = 0x171A21,
    .raised   = 0x1F242E,
    .hairline = 0x2A303B,
    .text     = 0xE8EAED,
    .quiet    = 0x98A2B3,
    .accent   = 0x5A8DEE,  // the common blue; a page may bring its own
    // Red is for errors only, and stands on the ground and on the bars. On
    // the chosen row (`raised`) it would be 4.1 to 1: too little. Use EC5F63
    // there if an error ever must stand on a row.
    .danger   = 0xE5484D,

    .top_h        = 56,
    .hint_h       = 40,
    .side         = 20,
    .row_h        = 34,
    .row_roomy    = 40,
    .roomy_rows   = 9,
    .row_dense    = 28,
    .chosen_w     = 4,
    .value_x      = 400,
    .scroll_w     = 4,
    .scroll_inset = 8,
    .head_top     = 20,
    .text_line    = 26,
    .keys_badge_x = 230,
    .keys_pad_x   = 500,
    .mark_gap     = 10,
    .body         = &tpk_menu_face_18,
    .title        = &tpk_menu_face_22,
};

// ---- Pixels ------------------------------------------------------------------

static uint16_t to565(uint32_t c) {
    return (uint16_t)((c >> 8 & 0xF800) | (c >> 5 & 0x07E0) | (c >> 3 & 0x001F));
}

#ifdef TPK_MENU_COUNT_PIXELS
// For the test: the pixels that were written
unsigned long tpk_menu_pixels;
#define COUNT(n) (tpk_menu_pixels += (unsigned long)(n))
#else
#define COUNT(n) ((void)0)
#endif

static void rect(uint16_t* pic, uint32_t colour, int x, int y, int w, int h) {
    const uint16_t c = to565(colour);
    if (x < 0) w += x, x = 0;
    if (y < 0) h += y, y = 0;
    if (x + w > W) w = W - x;
    if (y + h > H) h = H - y;
    if (w > 0 && h > 0) COUNT(w * h);
    for (int j = 0; j < h; j++) {
        uint16_t* p = pic + (y + j) * W + x;
        for (int i = 0; i < w; i++) {
            p[i] = c;
        }
    }
}

// A pixel takes `part` sixteenths (0 to 15 of 15) of a colour
static void blend(uint16_t* p, uint32_t colour, int part) {
    if (part <= 0) {
        return;
    }
    if (part >= 15) {
        *p = to565(colour);
        return;
    }
    const int r = (*p >> 11) * 255 / 31, g = (*p >> 5 & 63) * 255 / 63, b = (*p & 31) * 255 / 31;
    const int R = ((int)(colour >> 16 & 255) * part + r * (15 - part)) / 15;
    const int G = ((int)(colour >> 8 & 255) * part + g * (15 - part)) / 15;
    const int B = ((int)(colour & 255) * part + b * (15 - part)) / 15;
    *p          = (uint16_t)((R >> 3) << 11 | (G >> 2) << 5 | B >> 3);
}

static void dot(uint16_t* pic, uint32_t colour, int x, int y, int part) {
    if (x >= 0 && x < W && y >= 0 && y < H && part > 0) {
        COUNT(1);
        blend(pic + y * W + x, colour, part);
    }
}

// The machine's colour, or the common one
static uint32_t accent(const tpk_page_t* page) {
    return page->accent != 0 ? page->accent : look.accent;
}

// The machine's mark, its top left corner at x, y
static void mark(uint16_t* pic, uint32_t colour, int x, int y, const uint8_t* bits) {
    for (int j = 0; j < TPK_MENU_MARK; j++) {
        for (int i = 0; i < TPK_MENU_MARK; i++) {
            const uint8_t two = bits[(j * TPK_MENU_MARK + i) / 2];
            dot(pic, colour, x + i, y + j, i & 1 ? two & 15 : two >> 4);
        }
    }
}

// A filled circle with smooth edges; x and y in half pixels, so that a
// centre can be between two pixels
static void disc(uint16_t* pic, uint32_t colour, int x2, int y2, int r2) {
    for (int y = (y2 - r2) / 2 - 1; y <= (y2 + r2) / 2 + 1; y++) {
        for (int x = (x2 - r2) / 2 - 1; x <= (x2 + r2) / 2 + 1; x++) {
            int in = 0;  // of 16 points in the pixel
            for (int k = 0; k < 16; k++) {
                const int u = 8 * x + 2 * (k % 4) + 1 - 4 * x2, v = 8 * y + 2 * (k / 4) + 1 - 4 * y2;
                in += u * u + v * v <= 16 * r2 * r2;
            }
            dot(pic, colour, x, y, in * 15 / 16);
        }
    }
}

// A box with its corners cut, as a key has them
static void key_box(uint16_t* pic, uint32_t fill, uint32_t edge, int x, int y, int w, int h) {
    rect(pic, edge, x + 2, y, w - 4, h);
    rect(pic, edge, x, y + 2, w, h - 4);
    rect(pic, edge, x + 1, y + 1, w - 2, h - 2);
    rect(pic, fill, x + 2, y + 1, w - 4, h - 2);
    rect(pic, fill, x + 1, y + 2, w - 2, h - 4);
}

// ---- Letters -----------------------------------------------------------------

// The next character of UTF-8 text. What the font does not have is '?'.
static const tpk_glyph_t* next_glyph(const tpk_face_t* face, const char** text) {
    const unsigned char* s    = (const unsigned char*)*text;
    unsigned             code = *s++;
    if (code >= 0xC0) {
        const int more  = code >= 0xF0 ? 3 : code >= 0xE0 ? 2 : 1;
        code           &= 0x3F >> more;
        for (int i = 0; i < more && (*s & 0xC0) == 0x80; i++) {
            code = code << 6 | (*s++ & 0x3F);
        }
    }
    *text = (const char*)s;
    if (code >= 32 && code <= 126) return &face->glyphs[code - 32];
    if (code >= 160 && code <= 255) return &face->glyphs[code - 160 + 95];
    return &face->glyphs['?' - 32];
}

// In eighths of a pixel, as the font has its steps: a scaled face keeps its
// spacing over a long name that way
static int text_eighths(const tpk_face_t* face, const char* text) {
    int w = 0;
    while (*text != '\0') {
        w += next_glyph(face, &text)->advance;
    }
    return w;
}

static int text_width(const tpk_face_t* face, const char* text) {
    return (text_eighths(face, text) + 7) / 8;
}

// Returns where the text ends
static int draw_text(uint16_t* pic, const tpk_face_t* face, uint32_t colour, int x, int y, const char* text) {
    int pen = 0;  // eighths of a pixel from x
    while (*text != '\0') {
        const tpk_glyph_t* g    = next_glyph(face, &text);
        const uint8_t*     bits = face->bits + g->at;
        const int          left = x + (pen + 4) / 8 + g->x;
        for (int j = 0, n = 0; j < g->h; j++) {
            for (int i = 0; i < g->w; i++, n++) {
                dot(pic, colour, left + i, y + g->y + j, n % 2 ? bits[n / 2] & 15 : bits[n / 2] >> 4);
            }
        }
        pen += g->advance;
    }
    return x + (pen + 7) / 8;
}

// Text in at most `room` pixels. A text that is longer loses its middle:
// the start and the end of a file name say the most.
static int draw_fit(uint16_t* pic, const tpk_face_t* face, uint32_t colour, int x, int y, const char* text, int room) {
    if (text_width(face, text) <= room) {
        return draw_text(pic, face, colour, x, y, text);
    }
    char         cut[300];
    const size_t len  = strlen(text);
    size_t       head = 0, tail = len;  // bytes kept at the start, and where the end that is kept begins
    int          used  = text_eighths(face, "...");
    room              *= 8;
    // Three characters at the start for every two at the end, while they fit
    for (int turn = 0; head < tail && head + (len - tail) + 8 < sizeof(cut); turn++) {
        size_t n = 1;
        if (turn % 5 < 3) {
            while (((unsigned char)text[head + n] & 0xC0) == 0x80) n++;  // a whole character
        } else {
            while (n < tail - head && ((unsigned char)text[tail - n] & 0xC0) == 0x80) n++;
        }
        const char* c = turn % 5 < 3 ? text + head : text + tail - n;
        const int   w = next_glyph(face, &c)->advance;
        if (used + w > room) break;
        used += w;
        if (turn % 5 < 3)
            head += n;
        else
            tail -= n;
    }
    memcpy(cut, text, head);
    memcpy(cut + head, "...", 3);
    memcpy(cut + head + 3, text + tail, len - tail + 1);
    return draw_text(pic, face, colour, x, y, cut);
}

// ---- Where the rows are --------------------------------------------------------

typedef struct {
    int top;    // of the first row
    int pitch;  // from row to row
    int fit;    // rows on the page
    int count;  // rows there are
} place_t;

static int text_lines(const char* text) {
    int n = text != NULL && *text != '\0';
    for (const char* c = text; c != NULL && *c != '\0'; c++) {
        n += *c == '\n';
    }
    return n;
}

static place_t place(const tpk_page_t* page) {
    place_t p;
    p.top   = look.top_h;
    p.count = page->keys != NULL ? page->key_count : page->count;
    if (page->head != NULL) {
        p.top += look.head_top + look.title->height + 12 + text_lines(page->text) * look.text_line + 14;
    }
    if (page->keys != NULL) {
        p.pitch  = look.row_dense;
        p.top   += p.pitch;  // the names of the columns
    } else {
        p.pitch = page->dense ? look.row_dense : p.count <= look.roomy_rows ? look.row_roomy : look.row_h;
    }
    p.fit = (H - look.hint_h - p.top) / p.pitch;
    return p;
}

int tpk_menu_rows_fit(const tpk_page_t* page) {
    return place(page).fit;
}

int tpk_menu_row_at(const tpk_page_t* page, int x, int y, tpk_part_t* part) {
    const place_t p = place(page);
    if (page->keys != NULL || y < p.top || x < 0 || x >= W) {
        return -1;
    }
    const int row = page->first + (y - p.top) / p.pitch;
    if ((y - p.top) / p.pitch >= p.fit || row >= page->count) {
        return -1;
    }
    *part = TPK_PART_ROW;
    if (page->rows[row].change && page->rows[row].value != NULL) {
        if (x >= look.value_x - 34 && x < look.value_x - 4) *part = TPK_PART_LESS;
        if (x >= look.value_x - 4) *part = TPK_PART_MORE;
    }
    return row;
}

// ---- The bottom bar ------------------------------------------------------------

typedef enum {
    CAP_TEXT,
    CAP_F1,
    CAP_PAD_BOTTOM,
    CAP_PAD_RIGHT,
    CAP_MOUSE_LEFT,
    CAP_MOUSE_RIGHT
} cap_t;

// A key, a button or a mouse button, and what it does. Returns where the
// next one starts.
static int hint(uint16_t* pic, int x, cap_t cap, const char* name, const char* what) {
    const int top = H - look.hint_h, mid = top + look.hint_h / 2;
    switch (cap) {
        case CAP_TEXT: {
            const int w = text_width(look.body, name) + 16;
            key_box(pic, look.raised, look.hairline, x, mid - 13, w, 27);
            draw_text(pic, look.body, look.text, x + 8, mid - 9, name);
            x += w;
            break;
        }
        case CAP_F1:
            for (int j = 0; j < 32; j++) {
                for (int i = 0; i < 32; i++) {
                    const uint8_t b = tpk_icon_f1[j * 16 + i / 2];
                    dot(pic, TPK_ICON_F1_COLOUR, x + i - 4, mid - 16 + j, i % 2 ? b & 15 : b >> 4);
                }
            }
            x += 24;
            break;
        case CAP_PAD_BOTTOM:
        case CAP_PAD_RIGHT: {
            // The four buttons of a pad, the one that is meant in white
            static const int8_t at[4][2] = {{13, 5}, {21, 13}, {13, 21}, {5, 13}};  // top, right, bottom, left
            const int           lit      = cap == CAP_PAD_BOTTOM ? 2 : 1;
            for (int i = 0; i < 4; i++) {
                disc(pic, i == lit ? look.text : look.hairline, 2 * (x + at[i][0]) + 1, 2 * (mid - 13 + at[i][1]) + 1,
                     9);
            }
            x += 27;
            break;
        }
        case CAP_MOUSE_LEFT:
        case CAP_MOUSE_RIGHT: {
            // A mouse from above: the button that is meant in white
            const int y = mid - 13;
            key_box(pic, look.raised, look.quiet, x, y, 19, 27);
            rect(pic, look.quiet, x + 1, y + 11, 17, 1);
            rect(pic, look.quiet, x + 9, y + 1, 1, 10);
            rect(pic, look.text, cap == CAP_MOUSE_LEFT ? x + 2 : x + 10, y + 2, 7, 9);
            x += 19;
            break;
        }
    }
    return draw_text(pic, look.body, look.quiet, x + 8, mid - 9, what) + 28;
}

static void bottom_bar(uint16_t* pic, const tpk_page_t* page) {
    const int top = H - look.hint_h;
    rect(pic, look.bar, 0, top, W, look.hint_h);
    rect(pic, look.hairline, 0, top, W, 1);
    const char* help = page->note;
    if (help == NULL && page->rows != NULL && page->chosen >= 0 && page->chosen < page->count) {
        help = page->rows[page->chosen].help;
    }
    if (help != NULL) {
        draw_fit(pic, look.body, page->note != NULL && page->note_error ? look.danger : look.quiet, look.side,
                 top + look.hint_h / 2 - 9, help, W - 2 * look.side);
        return;
    }
    int x = look.side;
    switch (page->device) {
        case TPK_PAD:
            if (!page->back_only) x = hint(pic, x, CAP_PAD_BOTTOM, NULL, "Choose");
            hint(pic, x, CAP_PAD_RIGHT, NULL, "Back");
            break;
        case TPK_MOUSE:
            if (!page->back_only) x = hint(pic, x, CAP_MOUSE_LEFT, NULL, "Choose");
            hint(pic, x, CAP_MOUSE_RIGHT, NULL, "Back");
            break;
        default:
            if (!page->back_only) x = hint(pic, x, CAP_TEXT, "Enter", "Choose");
            x = hint(pic, x, CAP_TEXT, "Esc", "Back");
            if (page->hint_keys && !page->back_only) hint(pic, x, CAP_F1, NULL, "Keys");
            break;
    }
}

// ---- A page --------------------------------------------------------------------

// An arrow: X its dark edge, o white
static const char* const arrow[TPK_POINTER_H] = {
    "X",          "XX",          "XoX",     "XooX",     "XoooX",    "XooooX",    "XoooooX",   "XooooooX", "XoooooooX",
    "XooooooooX", "XoooooXXXXX", "XooXooX", "XoX XooX", "XX  XooX", "X    XooX", "     XooX", "      XX",
};

void tpk_menu_draw_pointer(uint16_t* pic, int x, int y) {
    for (int j = 0; j < TPK_POINTER_H; j++) {
        for (int i = 0; arrow[j][i] != '\0'; i++) {
            if (arrow[j][i] != ' ') {
                dot(pic, arrow[j][i] == 'X' ? look.ground : look.text, x + i, y + j, 15);
            }
        }
    }
}

// The ground, the top bar, and a question or an error: all of a page but its
// rows and its bottom bar
static void frame(uint16_t* pic, const tpk_page_t* page, const place_t* p) {
    // The ground above the rows and under them; each row brings its own
    const int rows_end = p->top + p->fit * p->pitch;
    rect(pic, look.ground, 0, look.top_h, W, p->top - look.top_h);
    rect(pic, look.ground, 0, rows_end, W, H - look.hint_h - rows_end);

    // The top bar: the page's name, and at the right the machine
    rect(pic, look.bar, 0, 0, W, look.top_h);
    rect(pic, look.hairline, 0, look.top_h - 1, W, 1);
    int right = W - look.side;
    if (page->machine != NULL) {
        right -= text_width(look.body, page->machine);
        draw_text(pic, look.body, look.quiet, right, (look.top_h - look.body->height) / 2, page->machine);
        if (page->mark != NULL) {
            right -= look.mark_gap + TPK_MENU_MARK;
            mark(pic, accent(page), right, (look.top_h - TPK_MENU_MARK) / 2, page->mark);
        }
        right -= 24;
    }
    if (page->title != NULL) {
        draw_fit(pic, look.title, look.text, look.side, (look.top_h - look.title->height) / 2, page->title,
                 right - look.side);
    }

    if (page->head != NULL) {
        int y = look.top_h + look.head_top;
        draw_fit(pic, look.title, page->error ? look.danger : look.text, look.side, y, page->head, W - 2 * look.side);
        y += look.title->height + 12;
        char line[120];
        for (const char* c = page->text; c != NULL && *c != '\0';) {
            const size_t n = strcspn(c, "\n");
            memcpy(line, c, n < sizeof(line) - 1 ? n : sizeof(line) - 1);
            line[n < sizeof(line) - 1 ? n : sizeof(line) - 1] = '\0';
            draw_fit(pic, look.body, look.quiet, look.side, y, line, W - 2 * look.side);
            y += look.text_line;
            c += n + (c[n] == '\n');
        }
    }

    if (page->keys != NULL) {
        // The names of the columns: what, on the badge, on a gamepad
        const int y = p->top - p->pitch + (p->pitch - look.body->height) / 2;
        draw_text(pic, look.body, look.quiet, look.keys_badge_x, y, "Badge");
        draw_text(pic, look.body, look.quiet, look.keys_pad_x, y, "Gamepad");
        rect(pic, look.hairline, look.side, p->top - 1, W - 2 * look.side, 1);
    }
}

// The row at a place on the page, 0 for the first that shows
static void slot(uint16_t* pic, const tpk_page_t* page, const place_t* p, int at) {
    const int  index   = page->first + at;
    const int  y       = p->top + at * p->pitch;
    const bool scrolls = p->count > p->fit;
    const int  edge    = W - look.side - (scrolls ? look.scroll_inset + look.scroll_w : 0);  // where its text ends
    const int  text_y  = y + (p->pitch - look.body->height) / 2;
    const bool chosen  = page->keys == NULL && index == page->chosen && index < p->count;
    // The chosen row: a little lighter, with a bar down its left edge
    rect(pic, chosen ? look.raised : look.ground, 0, y, W, p->pitch);
    if (chosen) {
        rect(pic, accent(page), 0, y, look.chosen_w, p->pitch);
    }
    if (index >= p->count) {
        return;
    }
    if (page->keys != NULL) {
        const tpk_key_row_t* k = &page->keys[index];
        draw_fit(pic, look.body, look.text, look.side, text_y, k->what, look.keys_badge_x - look.side - 12);
        if (k->badge != NULL) {
            draw_fit(pic, look.body, look.text, look.keys_badge_x, text_y, k->badge,
                     look.keys_pad_x - look.keys_badge_x - 12);
        }
        if (k->pad != NULL) {
            draw_fit(pic, look.body, look.text, look.keys_pad_x, text_y, k->pad, edge - look.keys_pad_x);
        }
        return;
    }
    const tpk_row_t* row = &page->rows[index];
    if (row->value == NULL) {
        draw_fit(pic, look.body, look.text, look.side, text_y, row->label, edge - look.side);
        return;
    }
    draw_fit(pic, look.body, look.text, look.side, text_y, row->label, look.value_x - look.side - 40);
    const int end = draw_fit(pic, look.body, row->quiet ? look.quiet : accent(page), look.value_x, text_y, row->value,
                             edge - look.value_x - 22);
    if (chosen && row->change) {
        // Left and Right change it
        draw_text(pic, look.body, look.quiet, look.value_x - 22, text_y, "<");
        draw_text(pic, look.body, look.quiet, end + 12, text_y, ">");
    }
}

// A thin bar at the right: how much of the list this page is, and where
static void scrollbar(uint16_t* pic, const tpk_page_t* page, const place_t* p) {
    if (p->count <= p->fit) {
        return;
    }
    const int x     = W - look.scroll_inset - look.scroll_w;
    const int track = p->fit * p->pitch - 2 * look.scroll_inset;
    int       thumb = track * p->fit / p->count;
    if (thumb < 16) thumb = 16;
    rect(pic, look.hairline, x, p->top + look.scroll_inset, look.scroll_w, track);
    rect(pic, accent(page), x, p->top + look.scroll_inset + (track - thumb) * page->first / (p->count - p->fit),
         look.scroll_w, thumb);
}

void tpk_menu_draw(uint16_t* pic, const tpk_page_t* page, unsigned parts, uint32_t rows) {
    const place_t p = place(page);
    if (parts & TPK_DRAW_FRAME) {
        frame(pic, page, &p);
        rows   = ~0u;
        parts |= TPK_DRAW_BOTTOM;
    }
    for (int at = 0; at < p.fit && at < 32; at++) {
        if (rows & (1u << at)) {
            slot(pic, page, &p, at);
        }
    }
    if (rows != 0 || (parts & TPK_DRAW_SCROLL)) {
        scrollbar(pic, page, &p);  // the rows are drawn over its place
    }
    if (parts & TPK_DRAW_BOTTOM) {
        bottom_bar(pic, page);
    }
}
