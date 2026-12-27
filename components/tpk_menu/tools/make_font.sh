#!/bin/sh
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: MIT
#
# Makes src/tpk_menu_font.c again from pax-gfx's Saira Regular.
#   tools/make_font.sh <folder of robotman2412__pax-gfx, built for the PC>
# To build pax-gfx for the PC, in a copy of that folder:
#   mkdir build && cd build
#   PAX_CMAKE_STANDALONE=Linux cmake .. -DCMAKE_C_FLAGS=-funsigned-char -DCMAKE_CXX_FLAGS=-funsigned-char
#   PAX_CMAKE_STANDALONE=Linux make
# -funsigned-char: pax-gfx reads UTF-8 through `char`, which has no sign on
# the badge and has one on a PC. Without it the letters past 127 come out
# empty.
set -e
here=$(cd "$(dirname "$0")" && pwd)
pax=${1:?the folder of pax-gfx}
out=$(mktemp -d)
gcc -O1 -Wall -funsigned-char -I "$pax/src" "$here/make_font.c" "$pax/build/libpax_graphics.a" -lstdc++ -lm -lpthread -o "$out/make_font"
"$out/make_font" "$here/../src/tpk_menu_font.c"
rm -r "$out"
