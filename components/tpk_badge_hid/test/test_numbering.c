// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// Which names the buttons of a gamepad get, on a PC, with hid-host's own
// reader of the descriptor (test/run.sh).

#include <assert.h>
#include <stdio.h>

#include "../src/badge_hid_drivers.c"

// An ordinary DirectInput pad: two sticks in x, y, z and rz, a hat, twelve
// buttons. Written for this test, in the layout of a Logitech F310 in its D
// mode.
static const uint8_t twelve_buttons[] = {
    0x05, 0x01, 0x09, 0x04, 0xA1, 0x01, 0xA1, 0x02,              // a joystick
    0x15, 0x00, 0x26, 0xFF, 0x00, 0x75, 0x08, 0x95, 0x04,        // four bytes:
    0x09, 0x30, 0x09, 0x31, 0x09, 0x32, 0x09, 0x35, 0x81, 0x02,  // x, y, z, rz
    0x25, 0x07, 0x75, 0x04, 0x95, 0x01, 0x09, 0x39, 0x81, 0x42,  // four bits: the hat
    0x05, 0x09, 0x19, 0x01, 0x29, 0x0C, 0x25, 0x01, 0x75, 0x01, 0x95, 0x0C, 0x81, 0x02,  // buttons 1 to 12
    0xC0, 0xC0};

// The Stadia controller's own, over USB. Each trigger is an axis and a button too: the left one is
// button 20 and the right one 19.
static const uint8_t stadia[] = {
    0x05, 0x01, 0x09, 0x05, 0xA1, 0x01, 0x85, 0x03, 0x05, 0x01, 0x75, 0x04, 0x95, 0x01, 0x25, 0x07,
    0x46, 0x3B, 0x01, 0x65, 0x14, 0x09, 0x39, 0x81, 0x42, 0x45, 0x00, 0x65, 0x00, 0x75, 0x01, 0x95,
    0x04, 0x81, 0x01, 0x05, 0x09, 0x15, 0x00, 0x25, 0x01, 0x75, 0x01, 0x95, 0x0F, 0x09, 0x12, 0x09,
    0x11, 0x09, 0x14, 0x09, 0x13, 0x09, 0x0D, 0x09, 0x0C, 0x09, 0x0B, 0x09, 0x0F, 0x09, 0x0E, 0x09,
    0x08, 0x09, 0x07, 0x09, 0x05, 0x09, 0x04, 0x09, 0x02, 0x09, 0x01, 0x81, 0x02, 0x75, 0x01, 0x95,
    0x01, 0x81, 0x01, 0x05, 0x01, 0x15, 0x01, 0x26, 0xFF, 0x00, 0x09, 0x01, 0xA1, 0x00, 0x09, 0x30,
    0x09, 0x31, 0x75, 0x08, 0x95, 0x02, 0x81, 0x02, 0xC0, 0x09, 0x01, 0xA1, 0x00, 0x09, 0x32, 0x09,
    0x35, 0x75, 0x08, 0x95, 0x02, 0x81, 0x02, 0xC0, 0x05, 0x02, 0x75, 0x08, 0x95, 0x02, 0x15, 0x00,
    0x26, 0xFF, 0x00, 0x09, 0xC5, 0x09, 0xC4, 0x81, 0x02, 0x05, 0x0C, 0x15, 0x00, 0x25, 0x01, 0x09,
    0xE9, 0x09, 0xEA, 0x75, 0x01, 0x95, 0x02, 0x81, 0x02, 0x09, 0xCD, 0x95, 0x01, 0x81, 0x02, 0x95,
    0x05, 0x81, 0x01, 0x85, 0x05, 0x06, 0x0F, 0x00, 0x09, 0x97, 0x75, 0x10, 0x95, 0x02, 0x27, 0xFF,
    0xFF, 0x00, 0x00, 0x91, 0x02, 0xC0,
};

static int bad;

static void check(const char* what, bool good) {
    if (!good) {
        printf("  wrong: %s\n", what);
        bad++;
    }
}

// The name of each button of the twelve-button pad, from a report of it
static void names(void) {
    static const struct {
        const char* name;
        uint32_t    bit;
    } want[12] = {{"left, x", X},         {"bottom, a", A},      {"right, b", B},      {"top, y", Y},
                  {"left shoulder", L1},  {"right shoulder", R1}, {"left trigger", L2}, {"right trigger", R2},
                  {"select", SELECT},     {"start", START},       {"left stick", L3},   {"right stick", R3}};
    hid_gamepad_t pad = {0};
    assert(hid_gamepad_open(&pad, twelve_buttons, sizeof(twelve_buttons), 0x046D, 0xC216));
    assert(pad.layout.button_count == 12);
    const gamepad_numbering_t numbering = gamepad_numbering(&pad, 0x046D, 0xC216);
    for (int i = 0; i < 12; i++) {
        const uint16_t bits      = (uint16_t)(0x8u | 1u << (4 + i));  // the hat at rest
        const uint8_t  report[6] = {128, 128, 128, 128, (uint8_t)bits, (uint8_t)(bits >> 8)};
        check(want[i].name, parse_gamepad_report(report, sizeof(report), &pad, numbering).buttons.val == want[i].bit);
    }
    hid_gamepad_close(&pad);
}

// A pad with buttons 1 to `buttons`, two sticks and a hat
static hid_gamepad_t made(int buttons) {
    hid_gamepad_t pad = {0};
    hid_layout_t* l   = &pad.layout;
    l->valid = l->x.present = l->y.present = l->z.present = l->rz.present = l->hat.present = true;
    l->button_count = (uint16_t)buttons;
    for (int i = 0; i < buttons; i++) {
        l->button_usage[i] = (uint8_t)(i + 1);
    }
    return pad;
}

static gamepad_numbering_t numbered(hid_gamepad_t pad) {
    return gamepad_numbering(&pad, 0x1234, 0x5678);
}

// Reports that a Stadia controller sent on a badge.
static void stadia_triggers(void) {
    static const struct {
        const char* name;
        uint8_t     report[11];
        bool        l2, r2;
        uint8_t     lt, rt;
    } sent[] = {
        {"Stadia, left trigger", {0x03, 0x08, 0x04, 0x00, 0x80, 0x80, 0x80, 0x80, 0xFF, 0x00, 0x00}, true, false, 255, 0},
        {"Stadia, right trigger", {0x03, 0x08, 0x08, 0x00, 0x80, 0x80, 0x80, 0x80, 0x00, 0xFF, 0x00}, false, true, 0, 255},
        {"Stadia, both triggers", {0x03, 0x08, 0x0C, 0x00, 0x80, 0x80, 0x80, 0x80, 0x98, 0xFF, 0x00}, true, true, 152, 255},
        {"Stadia, no trigger", {0x03, 0x08, 0x00, 0x00, 0x80, 0x80, 0x80, 0x80, 0x00, 0x00, 0x00}, false, false, 0, 0},
    };
    hid_gamepad_t pad = {0};
    check("Stadia, the descriptor", hid_gamepad_open(&pad, stadia, sizeof(stadia), 0x18D1, 0x9400));
    const gamepad_numbering_t numbering = gamepad_numbering(&pad, 0x18D1, 0x9400);
    for (size_t i = 0; i < sizeof(sent) / sizeof(sent[0]); i++) {
        gamepad_report_t g = parse_gamepad_report(sent[i].report, sizeof(sent[i].report), &pad, numbering);
        check(sent[i].name, g.buttons.l2 == sent[i].l2 && g.buttons.r2 == sent[i].r2 && g.lt == sent[i].lt && g.rt == sent[i].rt);
    }
}

int main(void) {
    names();
    stadia_triggers();

    // What was numbered the standard way still is
    hid_gamepad_t pad = made(12);
    pad.layout.brake.present = pad.layout.accelerator.present = true;
    check("12 buttons and analog triggers", numbered(pad) == GAMEPAD_NUMBERING_STANDARD);
    pad                   = made(12);
    pad.layout.rx.present = pad.layout.ry.present = true;
    check("12 buttons and six axes", numbered(pad) == GAMEPAD_NUMBERING_STANDARD);
    pad                    = made(12);
    pad.layout.hat.present = false;
    check("12 buttons and no hat", numbered(pad) == GAMEPAD_NUMBERING_STANDARD);
    pad                  = made(12);
    pad.layout.z.present = pad.layout.rz.present = false;
    check("12 buttons and one stick", numbered(pad) == GAMEPAD_NUMBERING_STANDARD);
    pad = made(12);
    // Android's numbers leave out 3, 6, 9 and 10
    static const uint8_t android[12] = {1, 2, 4, 5, 7, 8, 11, 12, 13, 14, 15, 17};
    memcpy(pad.layout.button_usage, android, sizeof(android));
    check("12 buttons with gaps in the numbers", numbered(pad) == GAMEPAD_NUMBERING_STANDARD);
    static const int others[] = {8, 10, 11, 13, 14, 15, 16};
    for (size_t i = 0; i < COUNT(others); i++) {
        check("another number of buttons", numbered(made(others[i])) == GAMEPAD_NUMBERING_STANDARD);
    }
    // and a DualShock 4's clone is still one
    pad                   = made(14);
    pad.layout.rx.present = pad.layout.ry.present = true;
    check("a clone of a DualShock 4", numbered(pad) == GAMEPAD_NUMBERING_PLAYSTATION);
    pad = made(12);
    check("Sony's DualShock 3", gamepad_numbering(&pad, SONY_VID, DUALSHOCK3_PID) == GAMEPAD_NUMBERING_DUALSHOCK3);

    puts(bad ? "tpk_badge_hid: FAILED" : "tpk_badge_hid: passed");
    return bad != 0;
}
