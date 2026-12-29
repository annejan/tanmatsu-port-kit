// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// See tpk_profiler.h. The first word of a task's control block points at its
// saved context (an RvExcFrame); that is up to date whenever the task is not
// running, which it is not while this task, with a higher priority on the
// same core, runs.
//
// tanmatsu-port-kit: tanmatsu-redalert components/vanillaconquer/port/profiler.c
// (1d1ff4c), with the ring of tanmatsu-snes components/snes/port/profiler.c
// (803052a): the last minute is kept, and the write is logged in pieces.
// Both are GPL-3.0-or-later; their author put this file under MIT here
// (2026-12-20). tools/profile_report.py makes the report.

#include "tpk_profiler.h"

#include "sdkconfig.h"

#include <stdio.h>
#include <string.h>

#include "esp_heap_caps.h"
#include "esp_memory_utils.h"
#include "soc/soc.h"
#include "freertos/semphr.h"
#include "esp_log.h"
#include "riscv/rvruntime-frames.h"

#define MAX_SAMPLES 6000  // a minute at 100 Hz: the last minute is kept

#define STACK_CODE 20  // flash code addresses taken from the stack: a rough backtrace

typedef struct {
    uint32_t pc;
    uint32_t ra;
    uint32_t state;  // eTaskState of the game task; bits 8-15: tpk_profiler_io
    uint32_t stack[STACK_CODE];
} sample_t;

volatile uint8_t tpk_profiler_io = TPK_PROFILER_IO_NONE;

static const char         TAG[]       = "tpk_profiler";
static sample_t*          samples     = NULL;
static volatile int       count       = 0;
static volatile bool      running     = false;
static TaskHandle_t       target      = NULL;
static TaskHandle_t       sampler     = NULL;
static SemaphoreHandle_t  done        = NULL;
static uint32_t           more_from = 0, more_to = 0;

#define STACK_WORDS 2048  // how far up the stack the search for code goes

// The saved context of the game's task, or NULL when the task has ended. Its
// control block is then free memory, whose first word can hold anything: a
// read through it was a load access fault (tanmatsu-sc2, at the power button,
// where the game's task ends before tpk_profiler_stop()). The state says so
// until the memory is used again, and no read here leaves the memory that is
// there, for the case that it was.
static const RvExcFrame* saved_context(uint32_t* state) {
    *state                  = (uint32_t)eTaskGetState(target);
    const RvExcFrame* frame = *(const RvExcFrame* const*)target;
    if (*state == eDeleted || (uintptr_t)frame % sizeof(uint32_t) != 0 || !esp_ptr_byte_accessible(frame) ||
        !esp_ptr_byte_accessible((const char*)(frame + 1) - 1)) {
        return NULL;
    }
    return frame;
}

static void sample_task(void* arg) {
    (void)arg;
    bool ended = false;  // the game's task
    while (running) {
        vTaskDelay(pdMS_TO_TICKS(10));  // 100 Hz at any tick rate
        uint32_t          state = 0;
        const RvExcFrame* frame = ended ? NULL : saved_context(&state);
        if (frame == NULL) {
            ended = true;  // for good: this task still waits for tpk_profiler_stop()
            continue;
        }
        sample_t* s = &samples[count % MAX_SAMPLES];
        memset(s, 0, sizeof(*s));
        s->pc    = frame->mepc;
        s->ra    = frame->ra;
        s->state = state | (uint32_t)tpk_profiler_io << 8;
        const uint32_t* words = (const uint32_t*)(frame + 1);
        int             found = 0;
        int             reach = STACK_WORDS;
        while (reach > 0 && !esp_ptr_byte_accessible(words + reach - 1)) {
            reach--;  // a stack at the end of the memory
        }
        // Only code in flash and in the range the app named: the game, FatFS and the C library. The
        // drivers and FreeRTOS in IRAM would fill the backtrace.
        for (int w = 0; w < reach && found < STACK_CODE; w++) {
            if ((words[w] >= SOC_IROM_LOW && words[w] < SOC_IROM_HIGH) || (words[w] >= more_from && words[w] < more_to)) {
                s->stack[found++] = words[w];
            }
        }
        count++;
    }
    xSemaphoreGive(done);
    vTaskDelete(NULL);
}

void tpk_profiler_code_range(const void* from, const void* to) {
    more_from = (uint32_t)from;
    more_to   = (uint32_t)to;
}

void tpk_profiler_start(TaskHandle_t task, int core) {
    samples = heap_caps_calloc(MAX_SAMPLES, sizeof(sample_t), MALLOC_CAP_SPIRAM);
    done    = xSemaphoreCreateBinary();
    if (samples == NULL || done == NULL) {
        return;
    }
    target  = task;
    count   = 0;
    running = true;
    if (xTaskCreatePinnedToCore(sample_task, CONFIG_TPK_PROFILER_TASK_NAME, 2048, NULL, 10, &sampler, core) != pdPASS) {
        running = false;  // else the stop waits for a task that is not there
        ESP_LOGE(TAG, "No memory for the sampler");
    }
}

void tpk_profiler_stop(const char* path) {
    if (!running) {
        return;
    }
    running = false;
    xSemaphoreTake(done, portMAX_DELAY);

    const int kept = count < MAX_SAMPLES ? count : MAX_SAMPLES;
    ESP_LOGI(TAG, "Writing %d samples", kept);
    FILE* f = fopen(path, "wb");
    if (f != NULL) {
        // In 500-sample pieces, logged, to see where a write stops
        for (int i = 0; i < kept; i += 500) {
            const int n = kept - i < 500 ? kept - i : 500;
            if (fwrite(samples + i, sizeof(sample_t), n, f) != (size_t)n) {
                ESP_LOGE(TAG, "Write failed at sample %d", i);
                break;
            }
            ESP_LOGI(TAG, "  %d written", i + n);
        }
        fclose(f);
    } else {
        ESP_LOGE(TAG, "Cannot open %s", path);
    }
    ESP_LOGI(TAG, "%d samples (the last %d ms) written to %s", kept, kept * 10, path);
    heap_caps_free(samples);
    samples = NULL;
}
