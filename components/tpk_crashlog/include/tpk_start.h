// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// Marks for the steps of an app's start, in RTC memory, and a limit on how
// long a step may take. The drivers of the panel and of the I2C bus have waits
// without an end, no watchdog looks at them, and until the first picture the
// panel keeps the launcher's blue: a start that hangs there looks like a crash
// and leaves nothing behind.
//
//   void app_main(void) {
//       const bool crashed = tpk_start_begin();  // in place of tpk_crashlog_pending()
//       tpk_start_step("badge");
//       bsp_device_initialize(...);
//       tpk_start_step("card");
//       ...
//       tpk_start_step("report");
//       tpk_crashlog_report_file("/sd/game/crash.txt");
//       if (crashed) bsp_device_restart_to_launcher();
//       tpk_start_step("game");
//       ...
//       tpk_start_done();
//   }
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "sdkconfig.h"

#ifdef __cplusplus
extern "C" {
#endif

#if !CONFIG_TPK_CRASHLOG
// Without CONFIG_TPK_CRASHLOG nothing is marked and no step has a limit.
static inline bool tpk_start_begin(void) { return false; }
static inline void tpk_start_step(const char* name) { (void)name; }
static inline void tpk_start_step_limit(const char* name, unsigned seconds) { (void)name; (void)seconds; }
static inline void tpk_start_done(void) {}
#else
/// First thing in app_main(), in place of tpk_crashlog_pending(), which it
/// calls: true when the previous run crashed or stalled, or when its start
/// hung. This run should then only report it (tpk_crashlog_report_file() or
/// tpk_crashlog_report()) and go to the launcher. If that hangs as well, the
/// badge goes to the launcher without a report. The first step is "app_main".
bool tpk_start_begin(void);

/// The next step of the start begins. `name` is the app's own; 23 characters
/// of it are kept. When the step takes longer than
/// CONFIG_TPK_START_STEP_SECONDS (20), the badge restarts into the app, and
/// tpk_start_begin() is true there. Call it from the task that does the step,
/// and again for each try of something that is tried more than once: the
/// report says where the task that called it last was waiting.
void tpk_start_step(const char* name);

/// As tpk_start_step(), with a limit of its own. 0: no limit, for a step that
/// waits for the player.
void tpk_start_step_limit(const char* name, unsigned seconds);

/// The start is over: no limit from here on. The stall detector
/// (tpk_crashlog_watch()) looks after the running game, and a step that is
/// named later does nothing. Call it before the task of the last step ends.
void tpk_start_done(void);

/// What a start leaves in RTC memory. Public, so that a debugger can read
/// `tpk_start_marks` while the badge hangs.
typedef struct {
    uint32_t magic;            ///< TPK_START_MAGIC
    uint32_t app;              ///< the first four bytes of the ELF's SHA-256
    uint32_t entry;            ///< TPK_START_ENTRY_MAGIC: the app's entry point ran, app_main() not yet
    uint32_t hung;             ///< TPK_START_HUNG_MAGIC: the limit ended the start in `step`
    uint32_t seconds;          ///< the step's limit
    char     step[24];         ///< the step that runs, or ran last; empty after tpk_start_done()
    char     task[16];         ///< from here on: the step's task when the limit came
    uint32_t state, mepc, ra;  ///< eTaskState and its saved registers
    uint32_t code[16];         ///< code addresses on its stack
} tpk_start_marks_t;

#define TPK_START_MAGIC       0x54535054u  // "TPST"
#define TPK_START_ENTRY_MAGIC 0x59525445u  // "ETRY"
#define TPK_START_HUNG_MAGIC  0x474e5548u  // "HUNG"

extern tpk_start_marks_t tpk_start_marks;
#endif

#ifdef __cplusplus
}
#endif
