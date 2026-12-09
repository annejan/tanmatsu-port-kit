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

#if CONFIG_TPK_DISPLAY_REFRESH_SIGNAL

/// True when the refresh callback is registered with the panel driver.
bool tpk_panel_refresh_available(void);

/// Forget a refresh signal that came before now. Call right after a flip.
void tpk_panel_refresh_clear(void);

/// Wait for the next refresh to start, at most `timeout_ms`. False on a
/// time-out, or when there is no refresh callback.
bool tpk_panel_refresh_wait(uint32_t timeout_ms);
#else
static inline bool tpk_panel_refresh_available(void) { return false; }
static inline void tpk_panel_refresh_clear(void) {}
static inline bool tpk_panel_refresh_wait(uint32_t timeout_ms) { (void)timeout_ms; return false; }
#endif

#ifdef __cplusplus
}
#endif
