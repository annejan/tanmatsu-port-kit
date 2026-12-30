// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// See tpk_crashlog.h. esp_panic_handler is wrapped
// (-Wl,--wrap=esp_panic_handler, as the ESP-IDF documentation describes):
// record, then hand over.
//
// MIT here since 2026-12-20, by its author; the files it comes from are
// GPL-3.0-or-later.
//
// tanmatsu-port-kit: tanmatsu-scummvm components/scummvm/port/crashlog.c
// (21f50cc: the stall stack scanned 2048 words deep for up to 64 code
// addresses, printed 8 to a line, and the stall line no longer overflows its
// buffer), which is tanmatsu-descent's two-run report (3162f4d) with those
// fixes. The plugin area of that port in the stall scan is a Kconfig option
// here, the task name and the limits are Kconfig (TPK_CRASHLOG_*), and the
// file is built only with CONFIG_TPK_CRASHLOG, in debug and release builds
// alike. Later, here: a second panic inside the wrapper keeps the part of the
// record that was written (ESP-IDF restarts at the third entry, and without
// a record the app started again: a loop, seen in tanmatsu-gta build 2), and
// the start after a stall goes to the launcher (tanmatsu-quake3 main/main.c,
// 6e1d446). The records carry the app's identity, the first four bytes of
// its ELF's SHA-256: on a badge with more than one app of this kit, an app
// reported the crash of another one (tanmatsu-homm2 build 5, 2026-12-23).

#include "tpk_crashlog.h"

#include "sdkconfig.h"

#include <errno.h>
#include <stdarg.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>

#include "bootloader_common.h"
#include "esp_app_desc.h"
#include "esp_attr.h"
#include "esp_heap_caps.h"
#include "esp_system.h"
#include <stdio.h>
#include <stdlib.h>
#include "esp_log.h"
#include "esp_memory_utils.h"
#include "esp_private/panic_internal.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "riscv/rvruntime-frames.h"
#include "tpk_crashlog_private.h"

#if CONFIG_TPK_CRASHLOG  // the panic wrapper and the stall detector

#define CRASH_MAGIC       0x52414b43  // "RAKC"
#define RECORDING_MAGIC   0x52414b52  // the wrapper is writing the record
#define CRASH_STACK_WORDS 48

typedef struct {
    uint32_t magic;
    int      core;
    uint32_t mepc, ra, sp, mcause, mtval;
    char     reason[48];
    char     task[16];
    uint32_t stack[CRASH_STACK_WORDS];
    uint32_t cut_short;  // a second panic came while this was written
    uint32_t app;        // app_id of the app that crashed
} crash_record_t;

static RTC_NOINIT_ATTR crash_record_t record;
static DRAM_ATTR uint8_t              panics_this_run = 0;
static DRAM_ATTR bool                 test_fault      = false;
static bool                           dropped_foreign = false;
static uint32_t                       dropped_app     = 0;

// Which app this is: RTC memory is the same for every app on the badge, and
// the records of two apps built with this kit sit at the same address. In
// RAM, because the panic wrapper must not read flash; set before app_main()
// and before most constructors. 0 until then, and two crashes that early
// still end in the launcher, because 0 matches 0.
static DRAM_ATTR uint32_t app_id = 0;

static void __attribute__((constructor(101))) set_app_id(void) {
    const uint8_t* sha = esp_app_get_description()->app_elf_sha256;
    app_id             = (uint32_t)sha[0] << 24 | (uint32_t)sha[1] << 16 | (uint32_t)sha[2] << 8 | sha[3];
}
static const char                     TAG[] = "crashlog";

// The run after a crash has started and reports it (tpk_crashlog_pending()).
#define REPORT_MAGIC (CRASH_MAGIC ^ 0xFFFFFFFFu)

void __real_esp_panic_handler(panic_info_t* info);

static void clear_app_slot(void) {
    // The launcher leaves the slug of the app to boot in RTC memory, and a
    // restart keeps it; clear it as bsp_device_restart_to_launcher() does.
#if CONFIG_BOOTLOADER_RESERVE_RTC_MEM
    memset(bootloader_common_get_rtc_retain_mem()->custom, 0, sizeof(uint64_t));
#endif
}

uint32_t tpk_crashlog_app(void) {
    return app_id;
}

void tpk_crashlog_to_launcher(void) {
    clear_app_slot();
    esp_restart();
}

// The report's lines. A release build has no log: ESP_LOGW is nothing there,
// and the file gets the lines from here. It is written with fwrite() only
// (see tpk_picolibc_fix).
static FILE* report_file = NULL;
static bool  report_whole;

void tpk_crashlog_line(const char* format, ...) {
    char    line[256];
    va_list args;
    va_start(args, format);
    vsnprintf(line, sizeof(line) - 1, format, args);  // room for the line end
    va_end(args);
    ESP_LOGW(TAG, "%s", line);
    if (report_file != NULL) {
        strcat(line, "\n");
        report_whole &= fwrite(line, 1, strlen(line), report_file) == strlen(line);
    }
}

void tpk_crashlog_test_wrapper_fault(void) {
    test_fault = true;
}

void tpk_crashlog_test_foreign_record(void) {
    app_id ^= 0xFFFFFFFFu;  // this run's records are another app's from here
}

void __wrap_esp_panic_handler(panic_info_t* info) {
    if (panics_this_run++ > 0) {
        // A second panic in this run: a fault in this function, below, or in
        // ESP-IDF's handler after it. ESP-IDF restarts at the third entry, so
        // nothing here is tried twice. Keep what the record holds.
        if (record.magic == RECORDING_MAGIC) {
            record.cut_short = 1;
            record.magic     = CRASH_MAGIC;
        }
        __real_esp_panic_handler(info);
        return;
    }
    if (record.app == app_id &&
        (record.magic == CRASH_MAGIC || record.magic == REPORT_MAGIC || record.magic == RECORDING_MAGIC)) {
        // Crashed again before the last crash was reported: give up on the
        // report and restart into the launcher, so that a crash at start-up
        // cannot loop. A record of another app is not this case: it is
        // written over below.
        record.magic = 0;
        clear_app_slot();
        __real_esp_panic_handler(info);
        return;
    }
    // The magic first: from here a fault comes back to the top of this
    // function. Then the fields in the order of what they can cost: the
    // registers, the reason, the task's name, and the stack last, because a
    // stack pointer that went wrong is what faults here.
    memset(&record, 0, sizeof(record));
    record.magic = RECORDING_MAGIC;
    record.app   = app_id;
    record.core  = info->core;
    const RvExcFrame* frame = (const RvExcFrame*)info->frame;
    if (frame != NULL) {
        record.mepc   = frame->mepc;
        record.ra     = frame->ra;
        record.sp     = frame->sp;
        record.mcause = frame->mcause;
        record.mtval  = frame->mtval;
    }
    if (info->reason != NULL) {
        strlcpy(record.reason, info->reason, sizeof(record.reason));
    }
    TaskHandle_t task = xTaskGetCurrentTaskHandleForCore(info->core);
    if (task != NULL) {
        strlcpy(record.task, pcTaskGetName(task), sizeof(record.task));
    }
    if (test_fault) {
        *(volatile int*)0 = 0;  // tpk_crashlog_test_wrapper_fault()
    }
    if (frame != NULL) {
        const uint32_t* stack = (const uint32_t*)frame->sp;
        for (int i = 0; i < CRASH_STACK_WORDS; i++) {
            if (!esp_ptr_byte_accessible(stack + i)) {
                break;
            }
            record.stack[i] = stack[i];
        }
    }
    record.magic = CRASH_MAGIC;

    // The restart goes into the app once more, on purpose: the launcher uses
    // the free RTC memory as heap and would overwrite the record. That run
    // only writes the report (app_main()) and goes to the launcher.
    __real_esp_panic_handler(info);
}

// The stall detector restarted the badge (below). A word of its own, not the
// stall record's magic: the record needs memory, the word does not.
#define STALLED_MAGIC 0x5a11ed03u
static RTC_NOINIT_ATTR uint32_t stall_restart;

static bool fault_before = false;  // what tpk_crashlog_pending() said

static bool find_fault(void) {
    const bool stalled = stall_restart == (STALLED_MAGIC ^ app_id);
    stall_restart      = 0;
    if ((record.magic == RECORDING_MAGIC || record.magic == CRASH_MAGIC || record.magic == REPORT_MAGIC) &&
        record.app != app_id) {
        // Another app's crash, which that app never reported: not ours to
        // report, and no reason to go to the launcher.
        dropped_foreign = true;
        dropped_app     = record.app;
        record.magic    = 0;
    }
    if (record.magic == RECORDING_MAGIC) {
        // A reset while the wrapper wrote the record (a watchdog).
        record.cut_short = 1;
        record.magic     = CRASH_MAGIC;
    }
    if (record.magic != CRASH_MAGIC) {
        record.magic = 0;  // also clears what RTC memory holds after power-on
        return stalled;
    }
    record.magic = REPORT_MAGIC;
    return true;
}

bool tpk_crashlog_pending(void) {
    fault_before = find_fault();
    return fault_before;
}

static void report_crash(void) {
    if (dropped_foreign) {
        dropped_foreign = false;
        tpk_crashlog_line("Dropped the crash record of another app (%08lx); this app is %08lx",
                          (unsigned long)dropped_app, (unsigned long)app_id);
    }
    if (record.magic != REPORT_MAGIC) {
        return;
    }
    record.magic = 0;

    tpk_crashlog_line("The previous run of this app (%08lx) crashed: '%s' on core %d in task '%.16s'",
                      (unsigned long)record.app, record.reason, record.core, record.task);
    tpk_crashlog_line("MEPC 0x%08lx RA 0x%08lx SP 0x%08lx MCAUSE 0x%08lx MTVAL 0x%08lx", (unsigned long)record.mepc,
                      (unsigned long)record.ra, (unsigned long)record.sp, (unsigned long)record.mcause,
                      (unsigned long)record.mtval);
    // Words on the stack that point into code are likely return addresses:
    // the closest thing to a backtrace without frame pointers.
    char line[160];
    int  len = 0;
    for (int i = 0; i < CRASH_STACK_WORDS; i++) {
        uint32_t word = record.stack[i];
        if (esp_ptr_executable((void*)word)) {
            len += snprintf(line + len, sizeof(line) - len, " 0x%08lx", (unsigned long)word);
            if (len > (int)sizeof(line) - 12) {
                tpk_crashlog_line("Code addresses on the stack:%s", line);
                len = 0;
            }
        }
    }
    if (len > 0) {
        tpk_crashlog_line("Code addresses on the stack:%s", line);
    }
    if (record.cut_short) {
        tpk_crashlog_line("A second fault cut this record short: the task or the stack can be missing");
    }
}

void tpk_crashlog_report(void) {
    report_crash();
    // A stall makes tpk_crashlog_pending() true as well, and a port that
    // goes to the launcher after this call must not lose that report.
    tpk_crashlog_report_stall();
    tpk_start_report();
}

bool tpk_crashlog_report_file(const char* path) {
    if (!fault_before && !tpk_start_hung()) {
        tpk_crashlog_report();  // a record of another app is dropped with a line in the log
        return false;
    }
    // "crash.txt" to "crash.old.txt"; a name without a dot gets ".old"
    char        old[128];
    const char* name = strrchr(path, '/');
    const char* dot  = strrchr(name != NULL ? name : path, '.');
    const int   stem = dot != NULL ? (int)(dot - path) : (int)strlen(path);
    if (snprintf(old, sizeof(old), "%.*s.old%s", stem, path, path + stem) < (int)sizeof(old) &&
        access(path, F_OK) == 0) {
        remove(old);  // FAT renames to no name that is there
        rename(path, old);
    }
    report_file  = fopen(path, "wb");
    report_whole = report_file != NULL;
    if (report_file == NULL) {
        ESP_LOGW(TAG, "No report in %s: errno %d", path, errno);
    }
    char elf[17] = "";
    esp_app_get_elf_sha256(elf, sizeof(elf));
    tpk_crashlog_line("Version %s, ELF %s, reports what ended its last run (reset reason %d)",
                      esp_app_get_description()->version, elf, (int)esp_reset_reason());
    tpk_crashlog_report();
    fault_before = false;
    if (report_file != NULL) {
        report_whole &= fflush(report_file) == 0 && fsync(fileno(report_file)) == 0;
        report_whole &= fclose(report_file) == 0;
        report_file = NULL;
    }
    return report_whole;
}

// ---------------------------------------------------------------------------
// Stall detector. When neither frames nor file reads make progress for
// STALL_SECONDS, record where every task is waiting and restart. Nothing is
// logged first: in the stalls seen so far the SD card hangs, and the log with
// it.

#define STALL_MAGIC      0x52415354  // "RAST"
#define STALL_SECONDS    CONFIG_TPK_CRASHLOG_STALL_SECONDS  // 30
#define STALL_TASKS      CONFIG_TPK_CRASHLOG_STALL_TASKS    // 16
#define STALL_CODE_WORDS 64
#define STALL_SCAN_WORDS 2048

typedef struct {
    char     name[16];
    uint8_t  state;  // eTaskState
    uint8_t  core;
    uint32_t mepc, ra;
    uint32_t code[STALL_CODE_WORDS];  // code addresses found on the stack
} stall_task_t;

typedef struct {
    uint32_t     magic;
    uint32_t     progress;
    int          count;
    stall_task_t tasks[STALL_TASKS];
    uint32_t     app;  // app_id of the app that stalled
} stall_record_t;

static RTC_NOINIT_ATTR stall_record_t stall;
static uint32_t more_from = 0, more_to = 0;

void tpk_crashlog_code_range(const void* from, const void* to) {
    more_from = (uint32_t)from;
    more_to   = (uint32_t)to;
}
static volatile uint32_t              progress_count = 0;
static volatile bool                  watch_paused   = false;

void tpk_crashlog_progress(void) {
    progress_count++;
}

void tpk_crashlog_pause(bool paused) {
    watch_paused = paused;
    progress_count++;
}

#if configUSE_TRACE_FACILITY
static void snapshot_tasks(void) {
    memset(&stall, 0, sizeof(stall));
    stall.progress = progress_count;
    UBaseType_t   total  = uxTaskGetNumberOfTasks();
    TaskStatus_t* status = heap_caps_calloc(total + 4, sizeof(TaskStatus_t), MALLOC_CAP_INTERNAL);
    if (status == NULL) {
        return;
    }
    UBaseType_t n = uxTaskGetSystemState(status, total + 4, NULL);
    for (UBaseType_t i = 0; i < n && stall.count < STALL_TASKS; i++) {
        stall_task_t* t = &stall.tasks[stall.count++];
        strlcpy(t->name, status[i].pcTaskName, sizeof(t->name));
        t->state = (uint8_t)status[i].eCurrentState;
        t->core  = (uint8_t)xTaskGetCoreID(status[i].xHandle);
        if (status[i].eCurrentState == eRunning) {
            continue;  // its saved context is stale
        }
        // The first word of a task's control block points at its saved
        // context, an RvExcFrame.
        const RvExcFrame* frame = *(const RvExcFrame* const*)status[i].xHandle;
        if (!esp_ptr_byte_accessible(frame)) {
            continue;
        }
        t->mepc               = frame->mepc;
        t->ra                 = frame->ra;
        const uint32_t* words = (const uint32_t*)(frame + 1);
        int             found = 0;
        for (int w = 0; w < STALL_SCAN_WORDS && found < STALL_CODE_WORDS; w++) {
            if (!esp_ptr_byte_accessible(words + w)) {
                break;
            }
            // Return addresses into the app (flash) only; with
            // CONFIG_TPK_CRASHLOG_STALL_PSRAM_CODE also code loaded into the
            // first 4 MB of PSRAM (ScummVM's plugins). Without code there, a
            // PSRAM range only collects data pointers. An app that runs
            // functions from RAM names their exact range with
            // tpk_crashlog_code_range(): the code only, not the data beside it.
            uint32_t a = words[w];
            if ((a >= 0x40000000 && a < 0x44000000) || (a >= more_from && a < more_to)
#if CONFIG_TPK_CRASHLOG_STALL_PSRAM_CODE
                || (a >= 0x48000000 && a < 0x48400000)
#endif
            ) {
                t->code[found++] = words[w];
            }
        }
    }
    free(status);
    stall.app   = app_id;
    stall.magic = STALL_MAGIC;
}

static void watch_task(void* arg) {
    (void)arg;
    uint32_t last  = progress_count;
    int      still = 0;
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(1000));
        uint32_t now = progress_count;
        if (now != last || watch_paused) {
            last  = now;
            still = 0;
            continue;
        }
        if (++still >= STALL_SECONDS) {
            snapshot_tasks();
#if CONFIG_TPK_CRASHLOG_STALL_TO_LAUNCHER
            // The restart starts this app again. tpk_crashlog_pending() then
            // says so, and that run reports and goes to the launcher: a
            // stall in the start cannot loop.
            stall_restart = STALLED_MAGIC ^ app_id;
#endif
            esp_restart();
        }
    }
}

#endif  // configUSE_TRACE_FACILITY

void tpk_crashlog_watch(void) {
#if configUSE_TRACE_FACILITY
    xTaskCreatePinnedToCore(watch_task, CONFIG_TPK_CRASHLOG_WATCH_TASK_NAME, 3072, NULL, configMAX_PRIORITIES - 2, NULL,
                            1);
#else
    ESP_LOGW(TAG, "No stall detector: it needs CONFIG_FREERTOS_USE_TRACE_FACILITY");
#endif
}

void tpk_crashlog_report_stall(void) {
    if (stall.magic != STALL_MAGIC) {
        return;
    }
    stall.magic = 0;
    if (stall.app != app_id) {
        tpk_crashlog_line("Dropped the stall record of another app (%08lx)", (unsigned long)stall.app);
        return;
    }
    static const char* states[] = {"running", "ready", "blocked", "suspended", "deleted", "invalid"};
    tpk_crashlog_line("The previous run stalled for %d s; where each task was:", STALL_SECONDS);
    for (int i = 0; i < stall.count && i < STALL_TASKS; i++) {
        const stall_task_t* t = &stall.tasks[i];
        char                line[STALL_CODE_WORDS * 11 + 1];
        size_t              len = 0;
        line[0]                 = '\0';
        for (int w = 0; w < STALL_CODE_WORDS && t->code[w] != 0 && len + 11 < sizeof(line); w++) {
            len += snprintf(line + len, sizeof(line) - len, " 0x%08lx", (unsigned long)t->code[w]);
        }
        tpk_crashlog_line("  %-16.16s %-9s core %d MEPC 0x%08lx RA 0x%08lx", t->name,
                          states[t->state < 6 ? t->state : 5], t->core == 0 || t->core == 1 ? t->core : -1,
                          (unsigned long)t->mepc, (unsigned long)t->ra);
        // The log takes lines of about 200 characters: 8 addresses a line.
        for (size_t off = 0; off < len; off += 88) {
            tpk_crashlog_line("    stack:%.88s", line + off);
        }
    }
}

#endif  // CONFIG_TPK_CRASHLOG

bool tpk_crashlog_previous_reset_crashed(void) {
    const esp_reset_reason_t reason = esp_reset_reason();
    return reason == ESP_RST_PANIC || reason == ESP_RST_INT_WDT || reason == ESP_RST_TASK_WDT ||
           reason == ESP_RST_WDT;
}
