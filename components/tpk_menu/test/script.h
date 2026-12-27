// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// The badge for a test on the PC: the four functions of tpk_menu_port.h, fed
// from a script of what a player does, in the badge's own structures (the
// BSP's events, tpk_badge_hid's gamepad report). The menu waits for the
// player, so a test writes down first what the player does, then calls the
// menu, then looks at what came back. The clock moves only when the menu
// waits: 10 ms a wait.
//
// A test of an app's own menu uses this file too (tanmatsu-picodrive,
// tools/host/test_menu.c).
#pragma once

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "tpk_menu.h"
#include "tpk_menu_port.h"

typedef enum {
    S_EVENT,
    S_PAD,
    S_MOUSE,
    S_WAIT,
    S_SHOT,
    S_MARK
} step_kind_t;
typedef struct {
    step_kind_t       kind;
    bsp_input_event_t event;
    bool              pad_in;
    gamepad_report_t  pad;
    int               dx, dy, wheel;
    uint8_t           buttons, pressed;
    int               ms;
    char              name[48];
} step_t;

#define MAX_STEPS 4096
static step_t          script[MAX_STEPS];
static int             script_steps, script_at;
static uint32_t        script_clock = 1000;
static tpk_menu_usb_t  script_usb;  // the pad and the mouse buttons as they are
static int             script_px = TPK_MENU_W / 2, script_py = TPK_MENU_H / 2;  // where the menu has its pointer
static const char*     script_test = "";
static const char*     script_shots;  // folder for pictures, or NULL
static uint16_t        script_pictures[2][TPK_MENU_W * TPK_MENU_H];
static const uint16_t* script_shown;     // the picture on the "panel"
static int             script_shows;     // pictures shown so far
static void (*script_mark)(int number);  // called at a mark() in the script

static uint16_t* script_picture(void) {
    return script_pictures[script_shown == script_pictures[0]];
}

static void script_show(const uint16_t* picture) {
    script_shown = picture;
    script_shows++;
}

static void script_save(const char* name) {
    if (script_shots == NULL || script_shown == NULL) {
        return;
    }
    char path[400];
    snprintf(path, sizeof(path), "%s/%s.ppm", script_shots, name);
    FILE* f = fopen(path, "wb");
    if (f == NULL) {
        printf("cannot write %s\n", path);
        exit(1);
    }
    fprintf(f, "P6 %d %d 255\n", TPK_MENU_W, TPK_MENU_H);
    for (int i = 0; i < TPK_MENU_W * TPK_MENU_H; i++) {
        const int r = script_shown[i] >> 11, g = script_shown[i] >> 5 & 63, b = script_shown[i] & 31;
        fputc(r << 3 | r >> 2, f);
        fputc(g << 2 | g >> 4, f);
        fputc(b << 3 | b >> 2, f);
    }
    fclose(f);
}

// ---- What the menu asks --------------------------------------------------------

// Pictures that the script asks for are taken when the menu looks at its
// input again: it has drawn what the step before did by then.
static void script_shots_due(void) {
    while (script_at < script_steps && (script[script_at].kind == S_SHOT || script[script_at].kind == S_MARK)) {
        if (script[script_at].kind == S_SHOT) {
            script_save(script[script_at].name);
        } else if (script_mark != NULL) {
            script_mark(script[script_at].ms);
        }
        script_at++;
    }
}

bool tpk_menu_port_event(bsp_input_event_t* event) {
    script_shots_due();
    if (script_at < script_steps && script[script_at].kind == S_EVENT) {
        *event = script[script_at++].event;
        return true;
    }
    return false;
}

void tpk_menu_port_usb(tpk_menu_usb_t* usb) {
    script_shots_due();
    script_usb.dx = script_usb.dy = script_usb.wheel = 0;
    script_usb.pressed                               = 0;
    if (script_at < script_steps && script[script_at].kind == S_PAD) {
        script_usb.pad    = script[script_at].pad_in;
        script_usb.report = script[script_at].pad;
        script_at++;
    } else if (script_at < script_steps && script[script_at].kind == S_MOUSE) {
        script_usb.dx      = script[script_at].dx;
        script_usb.dy      = script[script_at].dy;
        script_usb.wheel   = script[script_at].wheel;
        script_usb.buttons = script[script_at].buttons;
        script_usb.pressed = script[script_at].pressed;
        script_at++;
    }
    *usb = script_usb;
}

uint32_t tpk_menu_port_ms(void) {
    return script_clock;
}

void tpk_menu_port_wait(void) {
    script_shots_due();
    script_clock += 10;
    if (script_at >= script_steps) {
        printf("FAILED %s: the menu waits for the player, and the script has ended\n", script_test);
        exit(1);
    }
    if (script[script_at].kind == S_WAIT) {
        script[script_at].ms -= 10;
        if (script[script_at].ms <= 0) {
            script_at++;
        }
    }
}

// ---- What the player does ------------------------------------------------------
// (inline: a test that does not use one of these gets no warning for it)

static inline step_t* script_add(step_kind_t kind) {
    if (script_steps >= MAX_STEPS) {
        printf("the script is too long\n");
        exit(1);
    }
    step_t* s = &script[script_steps++];
    memset(s, 0, sizeof(*s));
    s->kind = kind;
    return s;
}

// A new test: the script is empty, and nothing is held
static inline void script_begin(const char* test) {
    // The menu returns on a press: letting go may be left over, nothing else
    for (; script_at < script_steps; script_at++) {
        const step_t* s = &script[script_at];
        const bool    let_go =
            (s->kind == S_EVENT && s->event.type == INPUT_EVENT_TYPE_NAVIGATION && !s->event.args_navigation.state) ||
            (s->kind == S_EVENT && s->event.type == INPUT_EVENT_TYPE_ACTION && !s->event.args_action.state) ||
            (s->kind == S_PAD && s->pad.buttons.val == 0 && s->pad.ly == 128) ||
            (s->kind == S_MOUSE && s->pressed == 0 && s->dx == 0 && s->dy == 0 && s->wheel == 0);
        if (!let_go) {
            printf("FAILED %s: %d steps of the script were not used\n", script_test, script_steps - script_at);
            exit(1);
        }
    }
    script_test  = test;
    script_steps = script_at = 0;
    memset(&script_usb, 0, sizeof(script_usb));
    script_clock += 1000;  // the menu was closed for a while
}

static inline void wait_ms(int ms) {
    script_add(S_WAIT)->ms = ms;
}

static inline void shot(const char* name) {
    snprintf(script_add(S_SHOT)->name, sizeof(((step_t*)0)->name), "%s", name);
}

// The test's script_mark(number) is called when the menu has drawn what the
// steps before this one did
static inline void mark(int number) {
    script_add(S_MARK)->ms = number;
}

static inline void nav_event(bsp_input_navigation_key_t key, bool down, uint32_t modifiers) {
    step_t* s                          = script_add(S_EVENT);
    s->event.type                      = INPUT_EVENT_TYPE_NAVIGATION;
    s->event.args_navigation.key       = key;
    s->event.args_navigation.state     = down;
    s->event.args_navigation.modifiers = modifiers;
}

// A key of the badge, pressed and let go
static inline void key(bsp_input_navigation_key_t k) {
    nav_event(k, true, 0);
    nav_event(k, false, 0);
}

static inline void fn_esc(void) {
    nav_event(BSP_INPUT_NAVIGATION_KEY_ESC, true, BSP_INPUT_MODIFIER_FUNCTION);
    nav_event(BSP_INPUT_NAVIGATION_KEY_ESC, false, BSP_INPUT_MODIFIER_FUNCTION);
}

static inline void power(void) {
    for (int down = 1; down >= 0; down--) {
        step_t* s                  = script_add(S_EVENT);
        s->event.type              = INPUT_EVENT_TYPE_ACTION;
        s->event.args_action.type  = BSP_INPUT_ACTION_TYPE_POWER_BUTTON;
        s->event.args_action.state = down;
    }
}

static inline void letter(char c) {
    step_t* s                    = script_add(S_EVENT);
    s->event.type                = INPUT_EVENT_TYPE_KEYBOARD;
    s->event.args_keyboard.ascii = c;
}

// The gamepad with these buttons down: a string of u d l r (D-pad), U D (the
// stick up and down), a b x y, s (Start), e (Select), h (Home). "": none.
static inline void pad_hold(const char* buttons) {
    step_t* s = script_add(S_PAD);
    s->pad_in = true;
    s->pad.lx = s->pad.ly = s->pad.rx = s->pad.ry = 128;
    s->pad.valid                                  = true;
    for (const char* c = buttons; *c != '\0'; c++) {
        switch (*c) {
            case 'u':
                s->pad.buttons.up = 1;
                break;
            case 'd':
                s->pad.buttons.down = 1;
                break;
            case 'l':
                s->pad.buttons.left = 1;
                break;
            case 'r':
                s->pad.buttons.right = 1;
                break;
            case 'U':
                s->pad.ly = 0;
                break;
            case 'D':
                s->pad.ly = 255;
                break;
            case 'a':
                s->pad.buttons.a = 1;
                break;
            case 'b':
                s->pad.buttons.b = 1;
                break;
            case 'x':
                s->pad.buttons.x = 1;
                break;
            case 'y':
                s->pad.buttons.y = 1;
                break;
            case 's':
                s->pad.buttons.start = 1;
                break;
            case 'e':
                s->pad.buttons.select = 1;
                break;
            case 'h':
                s->pad.buttons.home = 1;
                break;
            default:
                printf("pad_hold: %c?\n", *c);
                exit(1);
        }
    }
}

// A button of the pad, pressed and let go
static inline void pad(const char* buttons) {
    pad_hold(buttons);
    pad_hold("");
}

static inline void pad_out(void) {
    script_add(S_PAD);
}

// The mouse moves the pointer to a place on the panel
static inline void mouse_to(int x, int y) {
    step_t* s = script_add(S_MOUSE);
    s->dx     = x - script_px;
    s->dy     = y - script_py;
    script_px = x;
    script_py = y;
}

// button: 1 left, 2 right
static inline void click(int button) {
    step_t* s  = script_add(S_MOUSE);
    s->buttons = s->pressed = (uint8_t)button;
    script_add(S_MOUSE);  // let go
}

static inline void wheel(int steps) {
    script_add(S_MOUSE)->wheel = steps;
}
