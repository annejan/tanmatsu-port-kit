// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// What the menu needs of the badge: four functions. src/tpk_menu_badge.c has
// them for the BSP's input queue and tpk_badge_hid (CONFIG_TPK_MENU_BADGE).
// An app with USB code of its own turns that off and writes them itself;
// the test on the PC (test/) plays a script through them.
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "badge_hid_drivers.h"
#include "bsp/input.h"

typedef struct {
    bool             pad;      // a gamepad is in
    gamepad_report_t report;   // its latest report; .valid false: it sent none yet
    int              dx, dy;   // the mouse moved, since the call before
    int              wheel;    // and its wheel turned: more than 0 is up
    uint8_t          buttons;  // mouse buttons down now: bit 0 left, bit 1 right
    uint8_t          pressed;  // and those that went down since the call before
} tpk_menu_usb_t;

// The next event of the BSP's queue. False: there is none now.
bool     tpk_menu_port_event(bsp_input_event_t* event);
// The gamepad and the mouse. Without one, all of *usb is zero.
// The menu compares the gamepad with the call before, and takes nothing for a
// press at a call more than 250 ms after the one before. badge_hid_look()
// gives the state so that no short press is lost by that.
void     tpk_menu_port_usb(tpk_menu_usb_t* usb);
// A clock in milliseconds
uint32_t tpk_menu_port_ms(void);
// Wait about 10 ms
void     tpk_menu_port_wait(void);
