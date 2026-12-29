/*
 * Turns what badgeteam/hid-host decodes into the reports this project prints and navigates by.
 *
 * The report descriptor parsing itself lives in the hid-host component. What is left here is the
 * part that is about this project: named buttons, byte sized axes and a report the rest of the
 * firmware already knows how to read.
 *
 * SPDX-FileCopyrightText: 2024-2025 chegewara
 * SPDX-FileCopyrightText: 2025 Badge.Team
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"
#include "hid_gamepad.h"
#include "hid_layout.h"

/// @brief How a pad numbers its buttons
///
/// HID numbers the buttons of a gamepad but does not say what they are called, and the pads do
/// not agree. Each of these is one convention, and decides which name each number gets.
typedef enum {
    /// The numbering Linux and Android name: 1 A, 2 B, 4 X, 5 Y, 7 and 8 the shoulders. Stadia,
    /// 8BitDo and most pads made for Android.
    GAMEPAD_NUMBERING_STANDARD,
    /// DualShock 4, DualSense and their clones: 1 Square, 2 Cross, 3 Circle, 4 Triangle, 5 and 6
    /// the shoulders, 7 and 8 the triggers, 9 Share, 10 Options, 11 and 12 the stick presses.
    /// Also an ordinary DirectInput pad with twelve buttons (a Logitech F310 in its D mode).
    GAMEPAD_NUMBERING_PLAYSTATION,
    /// DualShock 3: 1 Select, 2 and 3 the stick presses, 4 Start, 5 to 8 the d-pad, 9 and 10 the
    /// triggers, 11 and 12 the shoulders, 13 Triangle, 14 Circle, 15 Cross, 16 Square, 17 PS.
    GAMEPAD_NUMBERING_DUALSHOCK3,
} gamepad_numbering_t;

/// @brief One gamepad report, with the buttons named the way this project uses them
///
/// The names are by position on the pad, as on an Xbox pad: a is the bottom face button, b the
/// right one, x the left one and y the top one, whatever the pad prints on them. Which button
/// number gets which name depends on how the pad numbers them, see gamepad_numbering_t.
typedef struct {
    uint8_t report_id;

    /// How this pad numbers its buttons, which decided the names below
    gamepad_numbering_t numbering;

    union {
        struct {
            uint32_t a : 1;
            uint32_t b : 1;
            uint32_t x : 1;
            uint32_t y : 1;

            uint32_t select : 1;
            uint32_t start  : 1;

            uint32_t l1 : 1;
            uint32_t r1 : 1;
            uint32_t l2 : 1;
            uint32_t r2 : 1;
            uint32_t l3 : 1;
            uint32_t r3 : 1;

            uint32_t home : 1;

            uint32_t l4 : 1;
            uint32_t r4 : 1;

            uint32_t up    : 1;
            uint32_t down  : 1;
            uint32_t left  : 1;
            uint32_t right : 1;

            uint32_t _reserved : 13;  // Up to 32 bits total
        };
        uint32_t val;
    } buttons;

    /// The directions with the sticks left out, so a drawing of the pad can light the d-pad only
    /// when the d-pad is what moved. The bitfield above merges all three sources, which is what
    /// navigating wants.
    bool dpad_up, dpad_down, dpad_left, dpad_right;

    /// Sticks, scaled to a byte with 128 in the middle whatever range the device reports in.
    /// An axis the device does not have reads as centered rather than as pushed hard one way.
    uint8_t lx, ly;
    uint8_t rx, ry;

    /// Analog triggers, 0 released and 255 pulled all the way. Zero on a pad without them.
    uint8_t lt, rt;

    /// Every button that is down, numbered the way the descriptor numbers them: bit n is set when
    /// the pad calls that one Button n+1. Handy for working out what an unfamiliar pad calls its
    /// buttons, and for anything the names above have no room for.
    uint32_t usage_buttons;

    /// False when the report was not a gamepad input report (another part of the device, or no
    /// layout yet). Everything else is then neutral and should be ignored.
    bool valid;
} gamepad_report_t;

/// @brief One mouse report
typedef struct {
    union {
        struct {
            uint8_t button1  : 1;
            uint8_t button2  : 1;
            uint8_t button3  : 1;
            uint8_t reserved : 5;
        };
        uint8_t val;
    } buttons;
    int16_t x_displacement;
    int16_t y_displacement;
    int8_t  scroll;
    /// Horizontal wheel. Mice report it through Consumer AC Pan, which is not parsed yet, so
    /// this reads zero for now.
    int8_t  tilt;
    /// False for a report that is not the mouse's own (another report ID: a battery level, a
    /// media key), which says nothing about the buttons
    bool    valid;
} mouse_report_t;

/// @brief Decode one report with the layout that was worked out when the device connected
mouse_report_t   handle_mouse_event(const uint8_t* const data, const int length);
gamepad_report_t handle_gamepad_event(const uint8_t* const data, const int length);

/// @brief Decode one report with a layout of your own, which is what the tests do
mouse_report_t   parse_mouse_report(const uint8_t* const data, const int length, const hid_layout_t* layout);
gamepad_report_t parse_gamepad_report(const uint8_t* const data, const int length, const hid_gamepad_t* gamepad,
                                      gamepad_numbering_t numbering);

/// @brief Work out how a pad numbers its buttons, from its IDs and the shape of its descriptor
gamepad_numbering_t gamepad_numbering(const hid_gamepad_t* gamepad, uint16_t vid, uint16_t pid);

/// @brief Work out how to read the reports of a device that just connected
///
/// The vendor and product ID are what the quirk table is keyed on, so a device that needs a nudge
/// before it says anything can be recognised. Pass zero for both when they are not known.
esp_err_t decode_descriptor_register_driver(const uint8_t* const desc, const int desc_len, const uint8_t proto,
                                            const uint16_t vid, const uint16_t pid);

/// @brief The quirks of the gamepad that is connected, NULL when it needs none or none is
///
/// The caller holds the USB handle, so sending the feature report that gets a device talking is
/// its job rather than this one's.
const hid_gamepad_quirk_t* badge_hid_gamepad_quirk(void);
