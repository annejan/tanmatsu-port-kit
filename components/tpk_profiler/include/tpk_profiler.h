// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// A tick sampling profiler, from tanmatsu-redalert. Every tick a task on the
// game's core preempts the game and records where it was (its saved program
// counter and return address, and 20 flash code addresses from its stack)
// and whether it was running or waiting. The last minute is kept;
// tpk_profiler_stop() writes the samples to a file. Turn them into a report
// with tools/profile_report.py <file> build/tanmatsu/application.elf. Measure
// before you explain a slow start-up: in Red Alert it was 72% waiting.
#pragma once

#include <stdint.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#ifdef __cplusplus
extern "C" {
#endif

/// What file call the game is in, set by the game's own file wrappers, so a
/// sample that waits for the SD card can tell which call it waits in.
enum { TPK_PROFILER_IO_NONE, TPK_PROFILER_IO_OPEN, TPK_PROFILER_IO_READ, TPK_PROFILER_IO_SEEK };
extern volatile uint8_t tpk_profiler_io;

/// Code outside flash that belongs in the backtraces, such as functions that
/// run from PSRAM. Call it before the start.
void tpk_profiler_code_range(const void* from, const void* to);

/// Start sampling `task`, which runs on `core`. When the task ends the
/// samples end; tpk_profiler_stop() still writes those before.
void tpk_profiler_start(TaskHandle_t task, int core);

/// Stop sampling and write the samples to `path`.
void tpk_profiler_stop(const char* path);

#ifdef __cplusplus
}
#endif
