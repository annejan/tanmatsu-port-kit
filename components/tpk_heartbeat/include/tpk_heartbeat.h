// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// The heartbeat: one line every few seconds with the frame rate, the free
// and the least-ever free heap, and how much stack each named task has left
// at its fullest. Descent II's level load used 244 KB of a 256 KB stack, and
// only this line showed it.
//
// The line goes to the log. A release build has no log and no console: there
// the same line goes to a test record, a text file on the SD card, with the
// reset reason at the start, a line at the quit, and a line when the run
// before crashed. Fetch the file over badgelink after a run with nobody at
// the badge.
//
// An app that calls neither tpk_heartbeat_start() nor tpk_heartbeat_record()
// pays nothing: no task, no file, and tpk_heartbeat_frame() is one add.
// Nothing here does its work inside a log call, because a release build
// compiles those out with their arguments.
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#ifdef __cplusplus
extern "C" {
#endif

/// Start the heartbeat: a line every `seconds` (0: CONFIG_TPK_HEARTBEAT_SECONDS)
/// in the log. A second call only changes the time between lines.
///
/// With ESP-IDF v6.1 and later the "least" free heap in the line, and
/// heap_caps_get_minimum_free_size() in the whole app, count from the first
/// call, not from the reset (README.md, "The least free heap").
void tpk_heartbeat_start(unsigned seconds);

/// Name a task for the line: "stack <task's name> N left", the fewest free
/// bytes its stack ever had. At most 4 tasks. Name the game's task, and each
/// task with a deep call chain.
void tpk_heartbeat_watch_stack(TaskHandle_t task);

/// Count a frame, from the present call. The line gives frames a second.
void tpk_heartbeat_frame(void);

/// The app's own part of the line (ticks, voices, pictures shown): write at
/// most `size` bytes of text with a terminating zero. Called on the
/// heartbeat task before each line.
typedef void (*tpk_heartbeat_extra_fn)(char* text, size_t size);
void tpk_heartbeat_set_extra(tpk_heartbeat_extra_fn fn);

/// Switch the test record on: every line goes to the file `path` too, and
/// the heartbeat starts when it does not run. Writes "start: ..." with the
/// build, the reset reason and the heap. Lines are added at the end of the
/// file, which is closed after each line, so a crash loses none: remove the
/// file before a test. Call it only for a test (a trigger file on the card
/// asks for it); every build can. False when the file cannot be written.
bool tpk_heartbeat_record(const char* path);

/// A line of the app's own in the record, with the time in front: a step of
/// a script, a picture that was saved, an error. As long as it needs to be.
/// Does nothing without a record. Not from an interrupt.
void tpk_heartbeat_note(const char* format, ...) __attribute__((format(printf, 1, 2)));

/// For the start that follows a crash (tpk_crashlog_pending()), which goes to
/// the launcher at once: adds "start: the run before this one crashed" to
/// the record at `path`, when that file is there. No tpk_heartbeat_record()
/// needed.
void tpk_heartbeat_note_crash(const char* path);

/// On the way to the launcher: "quitting to the launcher" in the record, and
/// no more lines after it.
void tpk_heartbeat_quit(void);

#ifdef __cplusplus
}
#endif
