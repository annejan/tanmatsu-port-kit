// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// Crash reports without a serial console: the panic handler keeps the
// registers and the top of the stack in RTC memory, which survives the
// restart, and the next run writes them to the log on the SD card. Turn the
// addresses into source lines with:
//   riscv32-esp-elf-addr2line -pfiaC -e build/tanmatsu/application.elf <addr>...
#pragma once

#include <stdbool.h>
#include "sdkconfig.h"

#ifdef __cplusplus
extern "C" {
#endif

/// True when the reset reason says the previous run ended in a panic or a
/// watchdog reset. A build without CONFIG_TPK_CRASHLOG checks this first
/// thing and goes to the launcher, so that a crash at start-up cannot loop.
bool tpk_crashlog_previous_reset_crashed(void);

#if !CONFIG_TPK_CRASHLOG
// Without CONFIG_TPK_CRASHLOG there is no record and no stall detector.
static inline bool tpk_crashlog_pending(void) { return false; }
static inline void tpk_crashlog_report(void) {}
static inline void tpk_crashlog_report_stall(void) {}
static inline bool tpk_crashlog_report_file(const char* path) { (void)path; return false; }
static inline void tpk_crashlog_watch(void) {}
static inline void tpk_crashlog_code_range(const void* from, const void* to) { (void)from; (void)to; }
static inline void tpk_crashlog_progress(void) {}
static inline void tpk_crashlog_pause(bool paused) { (void)paused; }
static inline void tpk_crashlog_test_wrapper_fault(void) {}
static inline void tpk_crashlog_test_foreign_record(void) {}
#else
/// Call first thing: true when the previous run crashed, or when the stall
/// detector ended it (CONFIG_TPK_CRASHLOG_STALL_TO_LAUNCHER, default on).
/// This run should then only report it (tpk_crashlog_report()) and go to the
/// launcher; if it crashes too, the badge restarts into the launcher.
bool tpk_crashlog_pending(void);

/// Log the report of the previous crash and of a stall in the previous run,
/// if there is one, and forget them: only the start right after the crash has
/// it, so with two log files it is in the old one after the next start. A record that another app left (the
/// records carry the first four bytes of the ELF's SHA-256) is dropped with
/// one log line: tpk_crashlog_pending() is false for it.
void tpk_crashlog_report(void);

/// Log the report of a stall in the previous run, if there is one.
/// tpk_crashlog_report() does this too.
void tpk_crashlog_report_stall(void);

/// In place of tpk_crashlog_report(), also for a release build without a log:
/// the same report, and after a crash, a stall or a start that hung
/// (tpk_start.h) the lines go to the file `path` as well, with the app's
/// version and ELF in front. Any other start leaves the file alone. The file
/// that was there is kept: "crash.txt" becomes "crash.old.txt". True when a
/// report was written whole. Mount the card first.
bool tpk_crashlog_report_file(const char* path);

/// Start the stall detector: when tpk_crashlog_progress() is not called for
/// CONFIG_TPK_CRASHLOG_STALL_SECONDS, it records where every task waits and
/// restarts the badge. The next start then goes to the launcher
/// (tpk_crashlog_pending()). Needs CONFIG_FREERTOS_USE_TRACE_FACILITY:
/// without it this does nothing, and the compiler warns at the call.
#if !CONFIG_FREERTOS_USE_TRACE_FACILITY
__attribute__((warning("no stall detector: set CONFIG_FREERTOS_USE_TRACE_FACILITY=y for this build, release too")))
#endif
void tpk_crashlog_watch(void);

/// Code outside flash that belongs in a stall record, such as functions that
/// run from PSRAM. Name the code only: a range with data in it collects data
/// pointers. Call it before the stall, best before tpk_crashlog_watch().
void tpk_crashlog_code_range(const void* from, const void* to);

/// Call on progress: from the event pump, which a pause screen also runs, and
/// on each file read. Not only from the present call.
void tpk_crashlog_progress(void);

/// Pause the stall detector while the game waits on purpose (joining Wi-Fi,
/// the exit path).
void tpk_crashlog_pause(bool paused);

/// For a test: the next panic faults once more inside the wrapper, after the
/// registers and the task's name are in the record. The next start must
/// still report the crash and go to the launcher.
void tpk_crashlog_test_wrapper_fault(void);

/// For a test: the records of this run are written as another app's. After
/// a crash the next start must not report it as its own, must log that it
/// dropped a record, and must run on.
void tpk_crashlog_test_foreign_record(void);
#endif

#ifdef __cplusplus
}
#endif
