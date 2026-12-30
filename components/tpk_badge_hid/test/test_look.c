// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// Does a short press reach the menu? The kit's own menu (tpk_menu.c with
// tpk_menu_badge.c) and its own USB code (badge_hid_host.c), on a PC, with a
// clock and a player: at each time the player's reports go in where the USB
// host gives them, also while the app reads a folder or draws a page. The
// app's part is a list of rows and what it does between two looks.

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// The clock is the test's: the stub's stands still
#define esp_timer_get_time stub_timer
#include "esp_timer.h"
#undef esp_timer_get_time
static int     clock_ms = 1000;
static int64_t esp_timer_get_time(void) { return (int64_t)clock_ms * 1000; }

#include "../src/badge_hid_host.c"
#include "../../tpk_menu/src/tpk_menu_badge.c"
#include "tpk_menu.h"

// ---- The player ----------------------------------------------------------------

// At `at` this is down on the gamepad: a, b, h (Home), d and u (D-pad), D (the
// stick down). Or the mouse went dx, dy with these buttons.
typedef struct {
    int         at;
    const char* pad;
    int         dx, dy, buttons;
} move_t;

static const move_t* moves;
static int           move_count, move_next, started, closes;
static gamepad_report_t gamepad_now;
static mouse_report_t   mouse_now;

gamepad_report_t handle_gamepad_event(const uint8_t* const data, const int length) {
    (void)data, (void)length;
    return gamepad_now;
}
mouse_report_t handle_mouse_event(const uint8_t* const data, const int length) {
    (void)data, (void)length;
    return mouse_now;
}

static void report(const move_t* m) {
    static const uint8_t data[8];
    if (m->pad == NULL) {
        mouse_now = (mouse_report_t){.x_displacement = (int16_t)m->dx, .y_displacement = (int16_t)m->dy, .valid = true};
        mouse_now.buttons.val = (uint8_t)m->buttons;
        hid_host_mouse_report_callback(data, sizeof(data));
        return;
    }
    gamepad_now = (gamepad_report_t){.lx = 128, .ly = 128, .rx = 128, .ry = 128, .valid = true};
    gamepad_now.buttons.a    = strchr(m->pad, 'a') != NULL;
    gamepad_now.buttons.b    = strchr(m->pad, 'b') != NULL;
    gamepad_now.buttons.home = strchr(m->pad, 'h') != NULL;
    gamepad_now.buttons.down = strchr(m->pad, 'd') != NULL;
    gamepad_now.buttons.up   = strchr(m->pad, 'u') != NULL;
    if (strchr(m->pad, 'D') != NULL) gamepad_now.ly = 255;
    hid_host_generic_report_callback(data, sizeof(data));
}

// Time goes by, and the player goes on
static void pass(int ms) {
    for (; ms > 0; ms--) {
        clock_ms++;
        while (move_next < move_count && moves[move_next].at <= clock_ms - started) {
            report(&moves[move_next++]);
        }
    }
}

void vTaskDelay(TickType_t ticks) { pass((int)ticks); }

// At the end of a test the power button closes the menu
esp_err_t bsp_input_get_queue(QueueHandle_t* queue) {
    *queue = (QueueHandle_t)1;
    return ESP_OK;
}
BaseType_t xQueueReceive(QueueHandle_t queue, void* item, TickType_t time) {
    (void)queue, (void)time;
    if (clock_ms - started < closes) return 0;
    bsp_input_event_t event = {.type = INPUT_EVENT_TYPE_ACTION};
    event.args_action.type  = BSP_INPUT_ACTION_TYPE_POWER_BUTTON;
    event.args_action.state = true;
    memcpy(item, &event, sizeof(event));
    return pdTRUE;
}
BaseType_t xQueueSend(QueueHandle_t queue, const void* item, TickType_t time) {
    (void)queue, (void)item, (void)time;
    return pdTRUE;
}

// ---- The app -------------------------------------------------------------------

static uint16_t* pictures[2];
static int       picture_next, draw_ms;
static uint16_t* picture(void) { return pictures[picture_next ^= 1]; }
static void      show(const uint16_t* shown) { (void)shown, pass(draw_ms); }

static tpk_menu_config_t config = {.machine = "Test", .picture = picture, .show = show};

static int  failed, checks;
static char did[200];

// A new test: nothing is held, and the menu was closed for a long time
static void begin(const move_t* list, int count, int end) {
    static const move_t rest[] = {{0, "", 0, 0, 0}, {0, NULL, 0, 0, 0}};
    moves = NULL, move_count = move_next = 0;
    report(&rest[0]), report(&rest[1]);
    clock_ms += 10000;
    tpk_menu_init(&config);
    moves = list, move_count = count, started = clock_ms, closes = end;
    draw_ms = 5;
    did[0]  = '\0';
}

// The menu, until the player closes it: each choice is written down, and the
// app is busy for so long after it
static void menu(int busy) {
    static const tpk_row_t rows[] = {{.label = "0"}, {.label = "1"}, {.label = "2"}, {.label = "3"}, {.label = "4"}};
    int                    row    = 0;
    for (;;) {
        const tpk_did_t what = tpk_menu_list("Rows", rows, 5, &row);
        const size_t    n    = strlen(did);
        snprintf(did + n, sizeof(did) - n, "%s%d ", what == TPK_CHOOSE ? "row " : what == TPK_BACK ? "back " : "close ", row);
        if (what == TPK_CLOSE) return;
        pass(busy);
    }
}

// The game: it reads the state each 16 ms, as a game does
static void game(int ms, bool get) {
    badge_hid_state_t state;
    for (int gone = 0; gone < ms; gone += 16) {
        if (get)
            badge_hid_get_state(&state);
        else
            badge_hid_take_state(&state, true, true);
        pass(16);
    }
    badge_hid_take_state(&state, true, true);
}

static void check(const char* what, const char* want) {
    checks++;
    if (strcmp(did, want) != 0) {
        printf("  %s: \"%s\", not \"%s\"\n", what, did, want);
        failed++;
    }
}

#define BEGIN(list, end) begin(list, sizeof(list) / sizeof(list[0]), end)

int main(void) {
    pictures[0] = calloc(TPK_MENU_W * TPK_MENU_H, 2);
    pictures[1] = calloc(TPK_MENU_W * TPK_MENU_H, 2);

    // A press on the first row, then more while the app is busy with it
    static const move_t taps[] = {{400, "a"}, {440, ""}, {500, "d"}, {530, ""}, {560, "D"}, {590, ""}, {620, "a"}, {650, ""}};
    BEGIN(taps, 3000), menu(0);
    check("taps while the menu waits", "row 0 row 2 close 2 ");
    BEGIN(taps, 3000), menu(700);
    check("taps while the app reads a folder", "row 0 row 2 close 2 ");
    BEGIN(taps, 3000), draw_ms = 180, menu(0);
    check("taps while a slow page is drawn", "row 0 row 2 close 2 ");
    BEGIN(taps, 3000), draw_ms = 300, menu(0);
    check("taps while a page of 300 ms is drawn", "row 0 row 2 close 2 ");

    static const move_t held[] = {{100, "a"}, {140, ""}, {500, "d"}, {1000, ""}};
    BEGIN(held, 3000), menu(700);
    check("a press that is still held at the first look", "row 0 close 1 ");
    static const move_t through[] = {{100, "a"}, {1500, ""}};
    BEGIN(through, 3000), menu(700);
    check("a button held through the pause is one press", "row 0 close 0 ");
    static const move_t many[] = {{100, "a"}, {140, ""},  {200, "u"}, {210, ""}, {220, "u"}, {230, ""}, {240, "u"}, {250, ""},
                                  {260, "u"}, {270, ""},  {280, "u"}, {290, ""}, {300, "u"}, {310, ""}, {320, "u"}, {330, ""},
                                  {340, "u"}, {350, ""},  {360, "u"}, {370, ""}, {380, "u"}, {390, ""}};
    BEGIN(many, 3000), menu(700);
    // Sixteen changes wait, the last one the pad as it is: seven presses, 0 to 3
    check("more taps than there is room for", "row 0 close 3 ");

    // The mouse: the pointer to the second row and a choice there; then, while
    // the app is busy, three rows down and a click
    static const move_t click[] = {{50, NULL, 0, -2000, 0}, {80, NULL, 0, 130, 0}, {150, "a"}, {180, ""},
                                   {300, NULL, 0, 60, 0}, {330, NULL, 0, 60, 0}, {400, NULL, 0, 0, 1}, {430, NULL, 0, 0, 0}};
    BEGIN(click, 3000), menu(0);
    check("a click while the menu waits", "row 1 row 4 close 4 ");
    BEGIN(click, 3000), menu(700);
    check("a click while the app reads a folder", "row 1 row 4 close 4 ");

    // What the game had is not the menu's
    static const move_t play[] = {{100, "a"}, {130, ""}, {200, "d"}, {230, ""}, {300, NULL, 50, 50, 1}, {330, NULL, 0, 0, 0}, {390, "h"}, {900, ""}};
    for (int get = 0; get < 2; get++) {
        BEGIN(play, 3000), game(400, get), menu(0);
        check(get ? "the game's presses, badge_hid_get_state()" : "the game's presses, badge_hid_take_state()", "close 0 ");
        checks++;
        if (clock_ms - started < 3000) printf("  the menu closed at the game's Home button\n"), failed++;
    }
    // An app that draws for a while before its menu opens
    BEGIN(play, 3000), game(400, false), pass(700), menu(0);
    check("a button of the game let go before the menu opens", "close 0 ");
    // A game that does not read the gamepad: nothing of it waits
    BEGIN(taps, 6000), pass(5000), menu(0);
    check("presses in a game that reads no gamepad", "close 0 ");

    // And what the menu had is not the game's
    static const move_t choose[] = {{100, "a"}, {120, ""}};
    BEGIN(choose, 1000), menu(0);
    badge_hid_state_t state;
    badge_hid_take_state(&state, true, true);
    checks++;
    if (state.gamepad_pressed != 0 || state.gamepad.buttons.val != 0) printf("  the menu's press comes to the game\n"), failed++;

    free(pictures[0]);
    free(pictures[1]);
    printf("short presses and the menu: %d of %d right\n", checks - failed, checks);
    return failed != 0;
}
