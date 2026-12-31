// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// See tpk_heartbeat.h.
//
// tanmatsu-port-kit: the test record is tanmatsu-fodder's
// (components/openfodder/port/of_tanmatsu.cpp testLine() and main/main.c,
// 86c1146 and later): a file that is opened, added to and closed for each
// line, so that a crash loses none, and that a start after a crash adds to
// only when it is there. The stack left in the line is tanmatsu-descent2's
// (components/dxx/port/dxx_tanmatsu.cpp heartbeat_task(), 91934e3). Both are
// GPL-3.0-or-later; their author wrote this file anew under MIT.
//
// Each value is read into a variable first and the line is made with
// snprintf(). Only the finished text goes to ESP_LOGI(), so a build without
// a log makes the same line for the record.

#include "tpk_heartbeat.h"

#include "sdkconfig.h"

#include <stdarg.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>

#include "esp_app_desc.h"
#include "esp_heap_caps.h"
#include "esp_idf_version.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/semphr.h"

static char const TAG[] = "tpk_heartbeat";

#define WATCHED 4

static atomic_uint       frames;
static TaskHandle_t      beat_task;
static volatile unsigned beat_seconds;
static TaskHandle_t      watched[WATCHED];
static tpk_heartbeat_extra_fn extra_fn;

// The record. `record_on` is the only thing a call reads when there is none.
static volatile bool     record_on;
static char              record_path[96];
static SemaphoreHandle_t record_lock;

static unsigned now_ms(void) {
    return (unsigned)(esp_timer_get_time() / 1000);
}

// The line's end. The file is closed again: FAT writes a file's size at the
// close, and the next line may never come.
static bool end_line(FILE* f, bool ok) {
    ok = ok && fputc('\n', f) != EOF;
    return fclose(f) == 0 && ok;
}

// One line at the end of the file.
static bool append(const char* path, const char* mode, const char* text) {
    FILE* f = fopen(path, mode);
    if (f == NULL) {
        return false;
    }
    fseek(f, 0, SEEK_END);
    return end_line(f, fputs(text, f) >= 0);
}

static void record_line(const char* text) {
    if (!record_on) {
        return;
    }
    xSemaphoreTake(record_lock, portMAX_DELAY);
    if (record_on) {
        append(record_path, "a", text);
    }
    xSemaphoreGive(record_lock);
}

static const char* reset_name(esp_reset_reason_t reason) {
    switch (reason) {
        case ESP_RST_POWERON:
            return "power on";
        case ESP_RST_SW:
            return "restart by software";
        case ESP_RST_PANIC:
            return "panic";
        case ESP_RST_INT_WDT:
            return "interrupt watchdog";
        case ESP_RST_TASK_WDT:
            return "task watchdog";
        case ESP_RST_WDT:
            return "watchdog";
        case ESP_RST_DEEPSLEEP:
            return "wake from deep sleep";
        case ESP_RST_BROWNOUT:
            return "brownout";
        case ESP_RST_USB:
            return "USB";
        case ESP_RST_JTAG:
            return "JTAG";
        default:
            return "other";
    }
}

// The least free heap counts from here with ESP-IDF v6.1 and later, not from
// the reset. Such a version takes 0 for the lowest size that a heap ever had
// when the heap is added after the start (heap_caps_add_region_with_caps() in
// heap_caps_init.c), and the pool of CONFIG_SPIRAM_MALLOC_RESERVE_INTERNAL is
// added then: the least internal RAM reads too low by that pool, for ever.
// There is no call to leave one heap out or to correct one, so all of them
// start again. What ESP-IDF counted before comes back with
// heap_caps_monitor_local_minimum_free_size_stop(), the fault with it. An app
// that starts the count again itself, for a level or a step, can go on so.
static void count_least(void) {
#if ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(6, 1, 0) && CONFIG_SPIRAM_MALLOC_RESERVE_INTERNAL > 0
    static atomic_flag counts = ATOMIC_FLAG_INIT;
    if (!atomic_flag_test_and_set(&counts)) {
        heap_caps_monitor_local_minimum_free_size_start();
    }
#endif
}

static void beat_task_entry(void* arg) {
    (void)arg;
    static char line[400];
    int64_t     last_us = esp_timer_get_time();
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(beat_seconds * 1000));
        const int64_t  now_us   = esp_timer_get_time();
        const unsigned made     = atomic_exchange(&frames, 0);
        const unsigned tenths   = (unsigned)((uint64_t)made * 10000000u / (uint64_t)(now_us - last_us));
        const unsigned internal = (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
        const unsigned in_least = (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL);
        const unsigned in_large = (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL);
        const unsigned psram    = (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
        const unsigned ps_least = (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_SPIRAM);
        last_us                 = now_us;
#if CONFIG_LOG_MAXIMUM_LEVEL < 3
        // No log in this build: without a record nobody reads the line.
        if (!record_on) {
            continue;
        }
#endif

        size_t at = (size_t)snprintf(line, sizeof(line),
                                     "%u ms: %u.%u fps, internal %u free (least %u, largest block %u), PSRAM %u free "
                                     "(least %u)",
                                     (unsigned)(now_us / 1000), tenths / 10, tenths % 10, internal, in_least, in_large,
                                     psram, ps_least);
        for (int i = 0; i < WATCHED && at < sizeof(line); i++) {
            const TaskHandle_t task = watched[i];
            if (task != NULL) {
                // In bytes: a stack "word" of ESP-IDF's FreeRTOS is one byte.
                const unsigned left = (unsigned)uxTaskGetStackHighWaterMark(task);
                at += (size_t)snprintf(line + at, sizeof(line) - at, ", stack %s %u left", pcTaskGetName(task), left);
            }
        }
        const tpk_heartbeat_extra_fn fn = extra_fn;
        if (fn != NULL && at + 3 < sizeof(line)) {
            line[at++] = ';';
            line[at++] = ' ';
            line[at]   = '\0';
            fn(line + at, sizeof(line) - at);
            line[sizeof(line) - 1] = '\0';
        }
        ESP_LOGI(TAG, "%s", line);
        record_line(line);
    }
}

void tpk_heartbeat_start(unsigned seconds) {
    count_least();
    beat_seconds = seconds != 0 ? seconds : CONFIG_TPK_HEARTBEAT_SECONDS;
    if (beat_task == NULL &&
        xTaskCreatePinnedToCore(beat_task_entry, CONFIG_TPK_HEARTBEAT_TASK_NAME, CONFIG_TPK_HEARTBEAT_TASK_STACK, NULL,
                                CONFIG_TPK_HEARTBEAT_TASK_PRIORITY, &beat_task,
                                CONFIG_TPK_HEARTBEAT_TASK_CORE) != pdPASS) {
        beat_task = NULL;
        ESP_LOGW(TAG, "No heartbeat task");
    }
}

void tpk_heartbeat_watch_stack(TaskHandle_t task) {
    for (int i = 0; i < WATCHED; i++) {
        if (watched[i] == task) {
            return;
        }
        if (watched[i] == NULL) {
            watched[i] = task;
            return;
        }
    }
}

void tpk_heartbeat_frame(void) {
    atomic_fetch_add_explicit(&frames, 1, memory_order_relaxed);
}

void tpk_heartbeat_set_extra(tpk_heartbeat_extra_fn fn) {
    extra_fn = fn;
}

bool tpk_heartbeat_record(const char* path) {
    if (path == NULL || strlen(path) >= sizeof(record_path)) {
        return false;
    }
    if (record_lock == NULL) {
        record_lock = xSemaphoreCreateMutex();
        if (record_lock == NULL) {
            return false;
        }
    }
    const esp_app_desc_t*    app = esp_app_get_description();
    char                     elf[17];
    char                     line[240];
    const esp_reset_reason_t reason = esp_reset_reason();
    esp_app_get_elf_sha256(elf, sizeof(elf));
    snprintf(line, sizeof(line), "start: %s %s, built %s %s, ELF %s, reset reason %d (%s), internal %u free, PSRAM %u free",
             app->project_name, app->version, app->date, app->time, elf, (int)reason, reset_name(reason),
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
    xSemaphoreTake(record_lock, portMAX_DELAY);
    strcpy(record_path, path);
    const bool written = append(record_path, "a", line);
    record_on          = written;
    xSemaphoreGive(record_lock);
    if (written && beat_task == NULL) {
        tpk_heartbeat_start(beat_seconds);
    }
    return written;
}

void tpk_heartbeat_note(const char* format, ...) {
    if (!record_on) {
        return;
    }
    const unsigned ms = now_ms();
    va_list        args;
    va_start(args, format);
    xSemaphoreTake(record_lock, portMAX_DELAY);
    // Straight into the file, with no buffer here: a result line can be long,
    // and what counts in it is often at its end.
    FILE* f = record_on ? fopen(record_path, "a") : NULL;
    if (f != NULL) {
        fseek(f, 0, SEEK_END);
        const bool ok = fprintf(f, "%u ms: ", ms) >= 0 && vfprintf(f, format, args) >= 0;
        end_line(f, ok);
    }
    xSemaphoreGive(record_lock);
    va_end(args);
}

void tpk_heartbeat_note_crash(const char* path) {
    // "r+" fails when the file is not there: no test ran, so no record.
    append(path, "r+", "start: the run before this one crashed");
}

void tpk_heartbeat_quit(void) {
    if (!record_on) {
        return;
    }
    tpk_heartbeat_note("quitting to the launcher");
    xSemaphoreTake(record_lock, portMAX_DELAY);
    record_on = false;
    xSemaphoreGive(record_lock);
}
