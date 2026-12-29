// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: BSD-2-Clause
//
// Logging only copies the line into a ring buffer; a task of its own writes
// the buffer to the card. Writing from the task that logs is not safe: a task
// that logs from inside the FAT filesystem (the SD card driver reporting a
// retry, a failed allocation) holds the volume's lock, and writing the line
// to the same card then waits for that lock: 10 seconds, until FatFS gives up.
//
// tanmatsu-port-kit: tanmatsu-duke3d components/duke3d/port/sdlog.c
// (fcb608c), with the fsync rule of tanmatsu-redalert
// components/vanillaconquer/port/sdlog.c (60c5825): after a write the file is
// marked unsynced, and synced on a warning, on stop, or 2 s after the last
// sync, so INFO lines reach the card without a heartbeat that asks for it.
// Sizes and the task from Kconfig (TPK_SDLOG_*).

#include "tpk_sdlog.h"

#include "sdkconfig.h"

#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

#define RING_SIZE  (CONFIG_TPK_SDLOG_RING_KB * 1024)
#define CHUNK_SIZE 2048
// A line is made in a buffer on the stack of the task that logs, and any task
// can log, also one with a stack of 2 KB: so the buffer is small, and a longer
// line gets a block of PSRAM for as long as it takes to queue it.
#define LINE_SIZE      256
#define LONG_LINE_SIZE 1024  // what is longer is cut

static char*          ring        = NULL;
static size_t         ring_head   = 0;  // where the next byte goes
static size_t         ring_tail   = 0;  // the next byte to write out
static unsigned       dropped     = 0;  // lines lost to a full buffer
static bool           want_sync   = false;
static portMUX_TYPE   ring_mux    = portMUX_INITIALIZER_UNLOCKED;
static FILE*          log_file    = NULL;
static TaskHandle_t   writer      = NULL;
static volatile bool  stopping    = false;
static SemaphoreHandle_t stopped  = NULL;
static vprintf_like_t old_vprintf = NULL;
static FILE*          console     = NULL;  // stdout when the log started
// drain() has one buffer, and the writer task and tpk_sdlog_flush() both call
// it. Never taken where a line is logged.
static SemaphoreHandle_t file_lock = NULL;

static void queue_text(const char* text, size_t len, bool sync) {
    taskENTER_CRITICAL(&ring_mux);
    size_t used = (ring_head - ring_tail + RING_SIZE) % RING_SIZE;
    if (len >= RING_SIZE - used) {
        dropped++;
    } else {
        for (size_t i = 0; i < len; i++) {
            ring[ring_head] = text[i];
            ring_head       = (ring_head + 1) % RING_SIZE;
        }
        want_sync |= sync;
    }
    taskEXIT_CRITICAL(&ring_mux);
}

// Marks a line that did not fit, and keeps its line end: without it the next
// line is glued on and looks lost. `size` is the buffer's; returns the length.
static int mark_cut(char* line, size_t size, const char* format) {
    const size_t format_len = strlen(format);
    const char*  mark       = format_len > 0 && format[format_len - 1] == '\n' ? " [cut]\n" : " [cut]";
    const size_t mark_len   = strlen(mark);
    memcpy(line + size - 1 - mark_len, mark, mark_len);
    return (int)size - 1;
}

static void queue_line(const char* format, va_list args) {
    char    line[LINE_SIZE];
    char*   text   = line;
    size_t  size   = sizeof(line);
    char*   longer = NULL;
    va_list again;
    va_copy(again, args);
    int len = vsnprintf(line, sizeof(line), format, args);
    if (len >= (int)sizeof(line) && !xPortInIsrContext()) {  // no heap in an interrupt
        const size_t want = len < LONG_LINE_SIZE ? (size_t)len + 1 : LONG_LINE_SIZE;
        longer            = heap_caps_malloc(want, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (longer != NULL) {
            text = longer;
            size = want;
            len  = vsnprintf(longer, want, format, again);
        }
    }
    va_end(again);
    if (len >= (int)size) {
        len = mark_cut(text, size, format);
    }
    if (len > 0) {
        // Errors and warnings reach the card soon, so the last ones before
        // a crash survive.
        queue_text(text, len, format[0] == 'E' || format[0] == 'W');
        if (writer != NULL && !xPortInIsrContext()) {
            xTaskNotifyGive(writer);
        }
    }
    heap_caps_free(longer);
}

static int sdlog_vprintf(const char* format, va_list args) {
    va_list copy;
    va_copy(copy, args);
    // Not vprintf(): the app may point stdout at a file on the card later,
    // and writing to the card from here is what the ring buffer avoids.
    int written = vfprintf(console != NULL ? console : stdout, format, args);
    if (ring != NULL) {
        queue_line(format, copy);
    }
    va_end(copy);
    return written;
}

int tpk_sdlog_printf(const char* format, ...) {
    va_list args;
    va_start(args, format);
    int written = sdlog_vprintf(format, args);
    va_end(args);
    return written;
}

// Moves what is in the ring buffer to the file. Returns true when it wrote.
static bool drain(bool* sync) {
    static char chunk[CHUNK_SIZE];
    size_t      len = 0;
    unsigned    lost;

    taskENTER_CRITICAL(&ring_mux);
    while (ring_tail != ring_head && len < CHUNK_SIZE) {
        chunk[len++] = ring[ring_tail];
        ring_tail    = (ring_tail + 1) % RING_SIZE;
    }
    lost    = dropped;
    dropped = 0;
    *sync |= want_sync;
    want_sync = false;
    taskEXIT_CRITICAL(&ring_mux);

    if (lost > 0) {
        // With fwrite(), as the text below: a file that gets both fwrite() and
        // fprintf() is what picolibc's fault needs (tpk_picolibc_fix).
        char      line[64];
        const int size = snprintf(line, sizeof(line), "[%u log lines lost: the log buffer was full]\n", lost);
        fwrite(line, 1, (size_t)size, log_file);
    }
    if (len > 0) {
        fwrite(chunk, 1, len, log_file);
    }
    return len > 0 || lost > 0;
}

static void writer_task(void* arg) {
    (void)arg;
    TickType_t last_sync = xTaskGetTickCount();
    bool       unsynced  = false;
    for (;;) {
        // Gather lines for a moment: one write for many lines.
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(1000));
        vTaskDelay(pdMS_TO_TICKS(200));

        bool sync  = false;
        bool wrote = false;
        xSemaphoreTake(file_lock, portMAX_DELAY);
        // At most what the buffer holds: with a task that logs without a
        // pause the buffer never gets empty, and a stop would wait for ever.
        for (size_t chunks = 0; chunks <= RING_SIZE / CHUNK_SIZE && drain(&sync); chunks++) {
            wrote = true;
        }
        if (wrote) {
            fflush(log_file);
            unsynced = true;
        }
        TickType_t now = xTaskGetTickCount();
        if (unsynced && (sync || stopping || now - last_sync >= pdMS_TO_TICKS(2000))) {
            fsync(fileno(log_file));
            last_sync = now;
            unsynced  = false;
        }
        if (stopping) {
            fclose(log_file);
            log_file = NULL;
            xSemaphoreGive(file_lock);
            xSemaphoreGive(stopped);
            // The task stays: a line logged on the other core while the log
            // stops may still notify it, and a notify to a deleted task writes
            // into freed memory. It sleeps here until the log starts again.
            // "stopping" alone is not enough: a stop that comes right after the
            // start, before this task ran, must still close the new file.
            while (stopping && log_file == NULL) {
                ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
            }
            last_sync = xTaskGetTickCount();
            unsynced  = false;
            continue;
        }
        xSemaphoreGive(file_lock);
    }
}

void tpk_sdlog_start(const char* path, const char* old_path) {
    if (log_file != NULL) {
        return;
    }
    if (old_path != NULL) {
        remove(old_path);
        rename(path, old_path);
    }
    if (ring == NULL) {
        ring = heap_caps_malloc(RING_SIZE, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    }
    if (stopped == NULL) {
        stopped = xSemaphoreCreateBinary();
    }
    if (file_lock == NULL) {
        file_lock = xSemaphoreCreateMutex();
    }
    if (ring == NULL || stopped == NULL || file_lock == NULL) {
        return;
    }
    FILE* file = fopen(path, "w");
    if (file == NULL) {
        return;
    }
    if (writer != NULL) {
        // The log was stopped before: wake the task that is still there.
        xSemaphoreTake(stopped, 0);
        taskENTER_CRITICAL(&ring_mux);
        log_file = file;
        stopping = false;
        taskEXIT_CRITICAL(&ring_mux);
        xTaskNotifyGive(writer);
        console     = stdout;
        old_vprintf = esp_log_set_vprintf(sdlog_vprintf);
        return;
    }
    log_file = file;
    // The stack in internal RAM: this task writes to the card.
    if (xTaskCreatePinnedToCore(writer_task, CONFIG_TPK_SDLOG_TASK_NAME, 4096, NULL, CONFIG_TPK_SDLOG_TASK_PRIORITY, &writer,
                                CONFIG_TPK_SDLOG_TASK_CORE) != pdPASS) {
        fclose(log_file);
        log_file = NULL;
        writer   = NULL;
        return;
    }
    console     = stdout;
    old_vprintf = esp_log_set_vprintf(sdlog_vprintf);
}

void tpk_sdlog_stop(void) {
    if (writer == NULL || stopping) {
        return;
    }
    if (old_vprintf != NULL) {
        esp_log_set_vprintf(old_vprintf);
        old_vprintf = NULL;
    }
    stopping = true;
    xTaskNotifyGive(writer);
    xSemaphoreTake(stopped, pdMS_TO_TICKS(3000));
}

void tpk_sdlog_sync(void) {
    taskENTER_CRITICAL(&ring_mux);
    want_sync = true;
    taskEXIT_CRITICAL(&ring_mux);
    if (writer != NULL) {
        xTaskNotifyGive(writer);
    }
}

void tpk_sdlog_flush(void) {
    if (log_file == NULL) {
        return;
    }
    xSemaphoreTake(file_lock, portMAX_DELAY);
    if (log_file != NULL) {  // the writer closes it when it stops
        bool sync = false;
        while (drain(&sync)) {
        }
        fflush(log_file);
        fsync(fileno(log_file));
    }
    xSemaphoreGive(file_lock);
}
