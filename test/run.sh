#!/bin/sh
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: MIT
#
# The kit's small tests on the PC: test/run.sh
# Each one includes its component's source, with the headers of ESP-IDF that
# it needs from test/stubs. tpk_menu and tpk_raster have tests of their own.
set -e
here=$(cd "$(dirname "$0")" && pwd)
kit=$(cd "$here/.." && pwd)
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
failed=0

# run <component> <source of the test> [more for the compiler]
run() {
    component=$kit/components/$1
    source=$component/test/$2
    shift 2
    gcc -std=gnu17 -O1 -g -D_GNU_SOURCE -Wall -Wextra -Werror -Wno-format-overflow -fsanitize=address,undefined -I "$here/stubs" -I "$component/include" "$@" \
        -o "$out/test" "$source"
    "$out/test" "$out" || { echo "$(basename "$component"): FAILED"; failed=1; }
}

run tpk_audio test_audio.c
run tpk_audio test_launcher_volume.c -I "$kit/components/tpk_audio/test/stubs"
run tpk_sdlog test_sdlog.c
run tpk_crashlog test_crashlog.c -I "$kit/components/tpk_crashlog/src" -Wno-pointer-to-int-cast -Wno-int-to-pointer-cast
run tpk_heartbeat test_heartbeat.c
run tpk_heartbeat test_heartbeat.c -DTEST_IDF_V60
run tpk_profiler test_profiler.c -Wno-pointer-to-int-cast
fix=$kit/components/tpk_picolibc_fix
run tpk_picolibc_fix test_picolibc_fix.c -I "$fix/test" "$fix/test/model.c" "$fix/src/tpk_picolibc_fix.c" -Wl,--wrap=__bufio_put

# The reader of the descriptors, badgeteam/hid-host, comes from an app's
# managed_components: TPK_MANAGED=<that folder>, or build examples/minimal once.
hid=${TPK_MANAGED:-$kit/examples/minimal/managed_components}/badgeteam__hid-host
if [ -f "$hid/include/hid_gamepad.h" ]; then
    run tpk_badge_hid test_numbering.c -I "$hid/include" "$hid/src/hid_gamepad.c" "$hid/src/hid_layout.c"
    # The menu with the real USB code. The linker drops what starts the USB
    # host, so that the test needs no USB host.
    menu=$kit/components/tpk_menu
    managed=$hid/..
    run tpk_badge_hid test_look.c -iquote "$managed/espressif__usb_host_hid/include" -I "$hid/include" \
        -I "$managed/badgeteam__badge-bsp" -I "$menu/include" -I "$menu/src" -Wno-sign-compare -Wno-unused-parameter -Wno-missing-field-initializers -Wno-unused-function \
        -ffunction-sections -fdata-sections -Wl,--gc-sections \
        "$menu/src/tpk_menu.c" "$menu/src/tpk_menu_draw.c" "$menu/src/tpk_menu_font.c"
else
    echo "tpk_badge_hid: NOT RUN, no hid-host in $hid: set TPK_MANAGED" >&2
    failed=1
fi
exit $failed
