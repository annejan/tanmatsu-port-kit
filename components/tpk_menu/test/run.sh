#!/bin/sh
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: MIT
#
# Builds and runs the test of tpk_menu on the PC, with the BSP's own input
# header and tpk_badge_hid's own report structure.
#   test/run.sh [folder for pictures]
# The headers of badgeteam/badge-bsp and badgeteam/hid-host come from an
# app's managed_components: TPK_MANAGED=<that folder>, or build
# examples/minimal once.
set -e
here=$(cd "$(dirname "$0")" && pwd)
kit=$(cd "$here/../../.." && pwd)
managed=${TPK_MANAGED:-$kit/examples/minimal/managed_components}
bsp=$managed/badgeteam__badge-bsp
hid=$managed/badgeteam__hid-host/include
[ -f "$bsp/bsp/input.h" ] || { echo "no bsp/input.h in $bsp: set TPK_MANAGED" >&2; exit 2; }
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
python3 "$here/../tools/make_mark.py" three > "$out/mark_three.h"
gcc -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -DTPK_MENU_COUNT_PIXELS -DTPK_MENU_CHECK_DRAW -I "$here/stubs" -I "$bsp" -I "$hid" \
    -I "$kit/components/tpk_badge_hid/include" -I "$here/../include" -I "$here/../src" -I "$here" -I "$out" \
    -o "$out/test_menu" "$here/test_menu.c" "$here/../src/tpk_menu.c" "$here/../src/tpk_menu_draw.c" \
    "$here/../src/tpk_menu_font.c"
if [ -n "$1" ]; then
    mkdir -p "$1"
    "$out/test_menu" "$out" "$1"
    # PNG beside each picture, when Python has PIL
    python3 - "$1" <<'PY' || true
import pathlib, sys
from PIL import Image
for p in sorted(pathlib.Path(sys.argv[1]).glob("*.ppm")):
    Image.open(p).save(p.with_suffix(".png"))
    p.unlink()
PY
else
    "$out/test_menu" "$out"
fi
