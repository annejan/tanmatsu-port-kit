// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// See tpk_start.h. tanmatsu-port-kit: tanmatsu-blakestone main/start.c
// (b96f0a5), with names for the steps in place of numbers, a limit for each
// step, and the report through tpk_crashlog.

#include "tpk_start.h"

#include "sdkconfig.h"

#if CONFIG_TPK_CRASHLOG

#include <stdio.h>
#include <string.h>

#include "esp_attr.h"
#include "esp_err.h"
#include "esp_memory_utils.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "riscv/rvruntime-frames.h"
#include "tpk_crashlog.h"
#include "tpk_crashlog_private.h"

#define CODE_WORDS (sizeof(tpk_start_marks.code) / sizeof(tpk_start_marks.code[0]))
#define SCAN_WORDS 1024

RTC_NOINIT_ATTR tpk_start_marks_t tpk_start_marks;

static tpk_start_marks_t     last;  // what the start before this one left
static esp_timer_handle_t    timer;
static volatile TaskHandle_t step_task;
static volatile uint32_t     steps;
static volatile bool         reporting;
static volatile bool         over;  // after tpk_start_done()

// On the timer's task, which has a higher priority than the main task: also
// when that one never gives up its core. With interrupts off ESP-IDF's
// interrupt watchdog makes a panic of it, which tpk_crashlog.c records.
static void look(void* arg) {
    (void)arg;
    static uint32_t seen;
    static uint32_t waited;
    if (steps != seen) {
        seen   = steps;
        waited = 0;
        return;
    }
    if (tpk_start_marks.seconds == 0 || ++waited < tpk_start_marks.seconds) {
        return;
    }
    if (reporting) {
        tpk_crashlog_to_launcher();
    }
    // First that it hung: a fault in what follows must not lose that.
    tpk_start_marks.hung = TPK_START_HUNG_MAGIC;
    const TaskHandle_t task = step_task;
    strlcpy(tpk_start_marks.task, pcTaskGetName(task), sizeof(tpk_start_marks.task));
    tpk_start_marks.state = (uint32_t)eTaskGetState(task);
    // The first word of a task's control block points at its saved context.
    const RvExcFrame* frame = *(const RvExcFrame* const*)task;
    if (esp_ptr_byte_accessible(frame)) {
        tpk_start_marks.mepc  = frame->mepc;
        tpk_start_marks.ra    = frame->ra;
        const uint32_t* words = (const uint32_t*)(frame + 1);
        size_t          found = 0;
        for (int i = 0; i < SCAN_WORDS && found < CODE_WORDS && esp_ptr_byte_accessible(words + i); i++) {
            if (words[i] >= 0x40000000 && words[i] < 0x44000000) {  // the app's code in flash
                tpk_start_marks.code[found++] = words[i];
            }
        }
    }
    esp_restart();  // into this app: its next start reports it
}

bool tpk_start_begin(void) {
    // Before anything is written over: random after power-on, and of any app
    // after another one.
    last = tpk_start_marks;
    if (last.magic != TPK_START_MAGIC || last.app != tpk_crashlog_app()) {
        memset(&last, 0, sizeof(last));
    }
    memset(&tpk_start_marks, 0, sizeof(tpk_start_marks));
    tpk_start_marks.app = tpk_crashlog_app();
    tpk_start_step("app_main");
    tpk_start_marks.magic = TPK_START_MAGIC;

    const bool crashed = tpk_crashlog_pending();
    reporting          = crashed || tpk_start_hung();

    const esp_timer_create_args_t args = {.callback = look, .name = "tpk-start"};
    if (esp_timer_create(&args, &timer) == ESP_OK) {
        esp_timer_start_periodic(timer, 1000000);
    }
    return reporting;
}

void tpk_start_step(const char* name) {
    tpk_start_step_limit(name, CONFIG_TPK_START_STEP_SECONDS);
}

void tpk_start_step_limit(const char* name, unsigned seconds) {
    if (over) {
        return;  // such as a message on the screen that the start shows too
    }
    strlcpy(tpk_start_marks.step, name, sizeof(tpk_start_marks.step));
    tpk_start_marks.seconds = seconds;
    step_task               = xTaskGetCurrentTaskHandle();
    steps++;
}

void tpk_start_done(void) {
    over                    = true;
    tpk_start_marks.step[0] = '\0';
    tpk_start_marks.seconds = 0;
    steps++;
    if (timer != NULL) {
        esp_timer_stop(timer);
        esp_timer_delete(timer);
        timer = NULL;
    }
}

bool tpk_start_hung(void) {
    return last.hung == TPK_START_HUNG_MAGIC;
}

void tpk_start_report(void) {
    if (!reporting || last.step[0] == '\0') {
        return;
    }
    if (!tpk_start_hung()) {
        tpk_crashlog_line("That was in the start of the app, in its step '%.23s'", last.step);
        memset(&last, 0, sizeof(last));
        return;
    }
    static const char* const states[] = {"running", "ready", "blocked", "suspended", "deleted"};
    tpk_crashlog_line("The last start of this app (%08lx) hung for %lu s in its step '%.23s'", (unsigned long)last.app,
                      (unsigned long)last.seconds, last.step);
    tpk_crashlog_line("Task '%.15s' was %s, MEPC 0x%08lx RA 0x%08lx", last.task,
                      last.state < 5 ? states[last.state] : "?", (unsigned long)last.mepc, (unsigned long)last.ra);
    char line[CODE_WORDS * 11 + 1] = "";
    int  len                       = 0;
    for (size_t i = 0; i < CODE_WORDS && last.code[i] != 0; i++) {
        len += snprintf(line + len, sizeof(line) - (size_t)len, " 0x%08lx", (unsigned long)last.code[i]);
    }
    tpk_crashlog_line("Code addresses on its stack:%s", len > 0 ? line : " none");
    memset(&last, 0, sizeof(last));  // once only, as the other reports
}

#endif  // CONFIG_TPK_CRASHLOG
