#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: MIT
"""A machine's mark for the menu's top bar (tpk_menu_config_t.mark).

    make_mark.py <shape> [name] > main/mark.h

A mark is 24 x 24 pixels in one colour: own, simple shapes, no maker's logo.
The menu draws it in the machine's accent colour. Each pixel is 4 bits (how
much of it the shape covers), row by row, the left pixel of two in the high
half of a byte: 288 bytes.

Shapes: three (three buttons in a slanting row), four (four buttons), pad (a
flat pad with a cross), handheld, floppy (a 3.5 inch disk), prompt (>_),
heart (8 x 7 pixels, three times as large).
"""
import math
import sys

SIZE = 24
FINE = 8  # each pixel is looked at in FINE x FINE places


def box(x, y, left, top, right, bottom):
    return left <= x < right and top <= y < bottom


def disc(x, y, cx, cy, r):
    return (x - cx) ** 2 + (y - cy) ** 2 < r * r


def line(x, y, ax, ay, bx, by, width):
    t = ((x - ax) * (bx - ax) + (y - ay) * (by - ay)) / ((bx - ax) ** 2 + (by - ay) ** 2)
    t = min(1.0, max(0.0, t))
    return math.hypot(x - ax - t * (bx - ax), y - ay - t * (by - ay)) < width / 2


def three(x, y):
    return disc(x, y, 4, 15.5, 3.2) or disc(x, y, 12, 12, 3.2) or disc(x, y, 20, 8.5, 3.2)


def four(x, y):
    return disc(x, y, 12, 4.7, 3.3) or disc(x, y, 12, 19.3, 3.3) or disc(x, y, 4.7, 12, 3.3) or disc(x, y, 19.3, 12, 3.3)


def pad(x, y):
    if not box(x, y, 0, 5, 24, 19) or box(x, y, 1.6, 6.6, 22.4, 17.4):
        return (box(x, y, 6, 8.5, 8.4, 15.5) or box(x, y, 3.6, 10.8, 10.8, 13.2)
                or disc(x, y, 14.6, 12.6, 1.7) or disc(x, y, 19, 12.6, 1.7))
    return True


def handheld(x, y):
    if not box(x, y, 5, 1, 19, 23) or box(x, y, 7, 3.5, 17, 12):
        return False
    return not (box(x, y, 8.8, 14, 10.4, 20) or box(x, y, 6.6, 16.2, 12.6, 17.8) or disc(x, y, 15.4, 16.5, 1.4))


def floppy(x, y):
    # The shutter above, the label below, one corner cut
    if not box(x, y, 2, 2, 22, 22) or x - y > 17:
        return False
    if box(x, y, 7, 2, 17, 9):
        return not box(x, y, 13, 3.5, 15.5, 7.5) and box(x, y, 8, 2, 16, 8)
    return not box(x, y, 6, 13, 18, 20.5)


def prompt(x, y):
    return line(x, y, 3, 6, 10, 12, 2.6) or line(x, y, 10, 12, 3, 18, 2.6) or box(x, y, 12, 17, 22, 19.4)


HEART = ["........", ".##..##.", "########", "########", ".######.", "..####..", "...##...", "........"]


def heart(x, y):
    return HEART[int(y) // 3][int(x) // 3] == "#"


SHAPES = {"three": three, "four": four, "pad": pad, "handheld": handheld, "floppy": floppy, "prompt": prompt,
          "heart": heart}


def main():
    if len(sys.argv) < 2 or sys.argv[1] not in SHAPES:
        sys.exit(__doc__)
    shape = SHAPES[sys.argv[1]]
    name = sys.argv[2] if len(sys.argv) > 2 else "mark_" + sys.argv[1]
    parts = []
    for j in range(SIZE):
        for i in range(SIZE):
            inside = sum(shape(i + (a + 0.5) / FINE, j + (b + 0.5) / FINE) for a in range(FINE) for b in range(FINE))
            parts.append(inside * 15 // (FINE * FINE))
    data = [parts[k] << 4 | parts[k + 1] for k in range(0, SIZE * SIZE, 2)]
    # REUSE-IgnoreStart
    print("// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer")
    print("// SPDX-License-Identifier: MIT")
    # REUSE-IgnoreEnd
    print("//")
    print(f"// The machine's mark in the menu's top bar: \"{sys.argv[1]}\", {SIZE} x {SIZE} pixels, 4 bits each.")
    print(f"// Made by the port kit's components/tpk_menu/tools/make_mark.py {sys.argv[1]} {name}: do not edit.")
    print("#pragma once")
    print()
    print("#include <stdint.h>")
    print()
    print(f"static const uint8_t {name}[{len(data)}] = {{")
    for k in range(0, len(data), SIZE // 2):
        print("    " + " ".join(f"0x{v:02X}," for v in data[k:k + SIZE // 2]))
    print("};")


if __name__ == "__main__":
    main()
