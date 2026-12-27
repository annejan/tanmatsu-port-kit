#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: MIT
"""Makes src/tpk_menu_icon.h from the launcher's picture of the F1 key.

    tools/make_icon.py <tanmatsu-launcher>/fat/tanmatsu/icons/f1.png

The picture has one colour and a mask; the table keeps the colour and the
mask at 4 bits a pixel.
"""
import pathlib
import sys

from PIL import Image

image = Image.open(sys.argv[1]).convert("RGBA")
assert image.size == (32, 32), image.size
pixels = list(image.get_flattened_data() if hasattr(image, "get_flattened_data") else image.getdata())
solid = [p for p in pixels if p[3] == 255]
colour = max(set(solid), key=solid.count)
rows = []
for y in range(32):
    row = [(pixels[y * 32 + x][3] + 8) // 17 for x in range(32)]
    rows.append("    " + " ".join("0x%X%X," % (row[i], row[i + 1]) for i in range(0, 32, 2)))
out = pathlib.Path(__file__).resolve().parent.parent / "src" / "tpk_menu_icon.h"
# The header of the file that is made, not of this one
# REUSE-IgnoreStart
out.write_text(
    "// SPDX-FileCopyrightText: 2025 Nicolai Electronics\n"
    "// SPDX-License-Identifier: MIT\n"
    "//\n"
    "// The sign of the F1 key, as the Tanmatsu's launcher shows it\n"
    "// (Nicolai-Electronics/tanmatsu-launcher, fat/tanmatsu/icons/f1.png): one\n"
    "// colour and a mask of 32 x 32 pixels, 4 bits a pixel, the first in the high\n"
    "// half of a byte. Made by tools/make_icon.py: do not change by hand.\n"
    "#pragma once\n\n"
    "#include <stdint.h>\n\n"
    "#define TPK_ICON_F1_COLOUR 0x%02X%02X%02X\n\n"
    "static const uint8_t tpk_icon_f1[32 * 16] = {\n%s\n};\n" % (colour[0], colour[1], colour[2], "\n".join(rows))
)
# REUSE-IgnoreEnd
