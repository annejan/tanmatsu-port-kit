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
    "$out/test" "$out" || failed=1
}

run tpk_sdlog test_sdlog.c
run tpk_heartbeat test_heartbeat.c
exit $failed
