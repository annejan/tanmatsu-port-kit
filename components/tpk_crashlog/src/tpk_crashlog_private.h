// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// Between tpk_crashlog.c and tpk_start.c.
#pragma once

#include <stdbool.h>
#include <stdint.h>

// The first four bytes of this app's ELF's SHA-256.
uint32_t tpk_crashlog_app(void);

// One line of the report: to the log, and to the report file while
// tpk_crashlog_report_file() has it open. Without a line end.
void tpk_crashlog_line(const char* format, ...) __attribute__((format(printf, 1, 2)));

// Restarts the badge into the launcher, as bsp_device_restart_to_launcher()
// does; this component does without the BSP.
void tpk_crashlog_to_launcher(void) __attribute__((noreturn));

// The start before this one hung.
bool tpk_start_hung(void);

// Reports it. After a crash: names the step of the start it came in.
void tpk_start_report(void);
