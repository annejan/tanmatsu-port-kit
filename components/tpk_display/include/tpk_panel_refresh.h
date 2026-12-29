// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// The panel's refresh signal (tpk_panel_refresh.c). Without
// CONFIG_TPK_DISPLAY_REFRESH_SIGNAL the file is left out of the build and
// tpk_panel_refresh_available() is false.

#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#include "sdkconfig.h"

/// The time between one refresh signal and the next. The panel refreshes
/// about every 16.68 ms. A signal that comes later than that was held up
/// (interrupts off for too long: a cache write-back of a whole picture, a
/// walk of the heap), and the panel can show it as a blink.
typedef struct {
    uint32_t refreshes;    ///< gaps counted
    uint32_t late;         ///< of those, CONFIG_TPK_DISPLAY_LATE_REFRESH_US or longer
    uint32_t longest_us;   ///< 0 when none was counted
    uint32_t shortest_us;
    uint64_t sum_us;       ///< of all gaps: the usual gap is sum_us / refreshes
} tpk_panel_refresh_stats_t;

#if CONFIG_TPK_DISPLAY_REFRESH_SIGNAL

/// True when the refresh callback is registered with the panel driver.
bool tpk_panel_refresh_available(void);

/// Forget a refresh signal that came before now. Call right after a flip.
void tpk_panel_refresh_clear(void);

/// Wait for the next refresh to start, at most `timeout_ms`. False on a
/// time-out, or when there is no refresh callback.
bool tpk_panel_refresh_wait(uint32_t timeout_ms);

/// The gaps since the last call with `restart`. With `restart` the count
/// begins again, so a game can count its play and its menu apart. The gap
/// that is open at that moment goes to the new count. All zero without a
/// refresh callback.
void tpk_panel_refresh_stats(tpk_panel_refresh_stats_t* out, bool restart);
#else
static inline bool tpk_panel_refresh_available(void) { return false; }
static inline void tpk_panel_refresh_clear(void) {}
static inline bool tpk_panel_refresh_wait(uint32_t timeout_ms) { (void)timeout_ms; return false; }
static inline void tpk_panel_refresh_stats(tpk_panel_refresh_stats_t* out, bool restart) {
    (void)restart;
    *out = (tpk_panel_refresh_stats_t){0};
}
#endif

#ifdef __cplusplus
}
#endif
