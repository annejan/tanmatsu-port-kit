// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// The app's entry point, ahead of ESP-IDF's call_start_cpu0
// (CONFIG_TPK_START_ENTRY). tanmatsu-port-kit: tanmatsu-blakestone
// main/entry.c (b96f0a5), first in tanmatsu-quake3 (6a8f08f); GPL there, MIT
// here by its author.
//
// Before it starts an app, the AppFS bootloader maps the app's file at
// 0x40000000 to read the segment headers, then maps the segments where they
// belong (badgeteam/appfs 2.1.0, bootloader_main/appfs_flashfunctions_wrapper.c,
// mmap_and_start_app). The cache lines it read through that first mapping
// can stay valid, and the app then reads the wrong bytes there. Which line
// goes stale, and what the app keeps there, changes with every build.
//
// Here every cached line of the flash window is dropped before ESP-IDF
// starts. Lines of flash are never dirty, so nothing is lost.
#include <stdint.h>

#include "esp32p4/rom/cache.h"
#include "esp_attr.h"
#include "soc/soc.h"
#include "tpk_start.h"

extern void call_start_cpu0(void);

void IRAM_ATTR __attribute__((noreturn)) tpk_start_entry(void) {
    Cache_Invalidate_Addr(CACHE_MAP_MASK, SOC_IROM_LOW, CONFIG_TPK_START_ENTRY_FLASH_MB * 1024u * 1024u);
    // The first mark. The others keep what the last start left, for
    // tpk_start_begin(), which also takes this one away.
    tpk_start_marks.entry = TPK_START_ENTRY_MAGIC;
    call_start_cpu0();
    __builtin_unreachable();
}
