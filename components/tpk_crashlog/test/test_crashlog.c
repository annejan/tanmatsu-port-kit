// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// tpk_crashlog and tpk_start on a PC (test/run.sh). Each start of the badge
// is a process of its own, so that only the RTC memory and the files go from
// one to the next.

#include <assert.h>
#include <setjmp.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/wait.h>

#include "../src/tpk_crashlog.c"
#include "../src/tpk_start.c"

extern char __start_rtc_noinit[], __stop_rtc_noinit[];

// Shared by all starts: what survives a restart, and what the test looks at
typedef struct {
    char             rtc[64 * 1024];
    rtc_retain_mem_t retain;  // custom[0]: the launcher asked for this app
    char             end[16];
    bool             crashed, written;
} badge_t;
static badge_t* badge;
static char     path[200], old_path[200];
static int      failures;

static struct {
    RvExcFrame frame;
    uint32_t   words[3000];
} stack;
static struct {
    void* top;
} task = {&stack};
static void (*tick)(void*);
static jmp_buf reset;
static int     frozen;  // seconds in which the game stood still

rtc_retain_mem_t* bootloader_common_get_rtc_retain_mem(void) { return &badge->retain; }
TaskHandle_t      xTaskGetCurrentTaskHandle(void) { return &task; }
eTaskState        eTaskGetState(TaskHandle_t t) { return t == &task ? eBlocked : eDeleted; }
UBaseType_t       uxTaskGetNumberOfTasks(void) { return 1; }
UBaseType_t       uxTaskGetSystemState(TaskStatus_t* status, UBaseType_t size, uint32_t* time) {
    (void)size, (void)time;
    status[0] = (TaskStatus_t){&task, "game", eBlocked};
    return 1;
}
bool esp_ptr_executable(const void* p) { return (uintptr_t)p >= 0x40000000 && (uintptr_t)p < 0x44000000; }
bool esp_ptr_byte_accessible(const void* p) {
    return (const char*)p >= (const char*)&stack && (const char*)p < (const char*)(&stack + 1);
}
int esp_timer_create(const esp_timer_create_args_t* args, esp_timer_handle_t* t) {
    tick = args->callback;
    *t   = &tick;
    return 0;
}
int  esp_timer_start_periodic(esp_timer_handle_t t, uint64_t us) { return t == &tick && us == 1000000 ? 0 : -1; }
int  esp_timer_stop(esp_timer_handle_t t) { return t == &tick ? 0 : -1; }
int  esp_timer_delete(esp_timer_handle_t t) { tick = NULL; return t == &tick ? 0 : -1; }
void esp_restart(void) { longjmp(reset, 1); }
void __real_esp_panic_handler(panic_info_t* info) { (void)info; longjmp(reset, 1); }
void vTaskDelay(TickType_t ticks) {  // the stall detector's second
    (void)ticks;
    assert(++frozen < 100);
}

static void seconds(int n) {
    while (n-- > 0 && tick != NULL) {
        tick(NULL);
    }
}

static void crash(void) {
    stack.frame.sp    = 0;
    panic_info_t info = {.core = 0, .reason = "Load access fault", .frame = &stack.frame};
    __wrap_esp_panic_handler(&info);
}

typedef enum { FINE, SLOW, HANG, WAIT, CRASH, CRASH_LATER, STALL } fault_t;

// An app as tpk_start.h shows it
static void app_main(fault_t fault) {
    badge->crashed = tpk_start_begin();
    tpk_start_step("badge");
    seconds(fault == HANG ? 40 : fault == SLOW ? 20 : 3);
    tpk_start_step("card");
    seconds(3);
    tpk_start_step("report");
    if (badge->crashed && fault == CRASH) {
        crash();
    }
    badge->written = tpk_crashlog_report_file(path);
    if (badge->crashed) {
        tpk_crashlog_to_launcher();
    }
    if (fault == CRASH) {
        crash();
    }
    tpk_start_step_limit("a question for the player", 0);
    seconds(fault == WAIT ? 1000 : 1);
    tpk_start_step_limit("game", 5);
    seconds(4);
    tpk_start_done();
    tpk_start_step("too late");
    seconds(100);
    if (fault == CRASH_LATER) {
        crash();
    }
    if (fault == STALL) {
        watch_task(NULL);
    }
}

// One start: "runs", "again" (a restart into the app) or "launcher"
static const char* start(fault_t fault, uint32_t app) {
    badge->retain.custom[0] = 1;
    badge->crashed          = false;
    badge->written          = false;
    strcpy(badge->end, "died");
    fflush(stdout);
    const pid_t child = fork();
    if (child == 0) {
        const size_t size = (size_t)(__stop_rtc_noinit - __start_rtc_noinit);
        assert(size <= sizeof(badge->rtc));
        memcpy(__start_rtc_noinit, badge->rtc, size);
        app_id ^= app;
        stack.frame.mepc = 0x40001234;
        stack.frame.ra   = 0x40005678;
        stack.words[0]   = 0x40010000;
        stack.words[9]   = 0x40010009;
        stack.words[10]  = 0x4ff00000;  // not code
        const bool ended = setjmp(reset) != 0;
        if (!ended) {
            app_main(fault);
        }
        strcpy(badge->end, !ended ? "runs" : badge->retain.custom[0] ? "again" : "launcher");
        memcpy(badge->rtc, __start_rtc_noinit, size);
        _exit(0);
    }
    int status;
    waitpid(child, &status, 0);
    return badge->end;
}

static bool file_has(const char* name, const char* want) {
    static char text[8192];
    FILE*       f = fopen(name, "rb");
    if (f == NULL) {
        return false;
    }
    text[fread(text, 1, sizeof(text) - 1, f)] = '\0';
    fclose(f);
    return strstr(text, want) != NULL;
}

static void check(bool good, const char* what, int line) {
    if (!good) {
        printf("tpk_crashlog: line %d: %s: FAILED (%s, crashed %d)\n", line, what, badge->end, badge->crashed);
        failures++;
    }
}
#define CHECK(x) check(x, #x, __LINE__)
#define ENDS(how, ...) check(strcmp(start(__VA_ARGS__), how) == 0, "start(" #__VA_ARGS__ ") ends with " #how, __LINE__)

int main(int argc, char** argv) {
    assert(argc == 2);
    snprintf(path, sizeof(path), "%s/crash.txt", argv[1]);
    snprintf(old_path, sizeof(old_path), "%s/crash.old.txt", argv[1]);
    badge = mmap(NULL, sizeof(*badge), PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    assert(badge != MAP_FAILED);

    // What RTC memory holds after power-on or after the launcher's heap
    srand(1);
    for (int i = 0; i < 100; i++) {
        for (size_t b = 0; b < sizeof(badge->rtc); b++) {
            badge->rtc[b] = i == 0 ? 0 : i == 1 ? (char)0xff : (char)rand();
        }
        ENDS("runs", i % 2 ? FINE : SLOW, 0);
        CHECK(!badge->crashed && !badge->written);
    }
    ENDS("runs", WAIT, 0);  // a step without a limit
    CHECK(access(path, F_OK) != 0);

    // A hang: into the app again, a report, the launcher, and it is forgotten
    ENDS("again", HANG, 0);
    CHECK(access(path, F_OK) != 0);
    ENDS("launcher", FINE, 0);
    CHECK(badge->crashed && badge->written);
    CHECK(file_has(path, "Version 1.0, ELF 0123abcd"));
    CHECK(file_has(path, "The last start of this app (12345678) hung for 20 s in its step 'badge'\n"));
    CHECK(file_has(path, "Task 'main' was blocked, MEPC 0x40001234 RA 0x40005678\n"));
    CHECK(file_has(path, "Code addresses on its stack: 0x40010000 0x40010009\n"));
    ENDS("runs", FINE, 0);
    CHECK(!badge->crashed && !badge->written && file_has(path, "'badge'"));

    // A crash in the start: the step, and the older report is kept
    ENDS("again", CRASH, 0);
    ENDS("launcher", FINE, 0);
    CHECK(badge->written && file_has(path, "crashed: 'Load access fault' on core 0 in task 'main'\n"));
    CHECK(file_has(path, "That was in the start of the app, in its step 'report'\n"));
    CHECK(!file_has(path, "hung") && file_has(old_path, "hung for 20 s"));

    // A crash after the start names no step
    ENDS("again", CRASH_LATER, 0);
    ENDS("launcher", FINE, 0);
    CHECK(badge->written && file_has(path, "crashed") && !file_has(path, "in its step"));
    CHECK(file_has(old_path, "in its step 'report'"));

    // A stall of the running game
    ENDS("again", STALL, 0);
    ENDS("launcher", FINE, 0);
    CHECK(badge->written && file_has(path, "The previous run stalled for 30 s"));
    CHECK(file_has(path, "stack: 0x40010000 0x40010009\n") && !file_has(path, "in its step"));

    // The start that reports hangs or crashes too: the launcher, no loop
    ENDS("again", HANG, 0);
    ENDS("launcher", HANG, 0);
    CHECK(badge->crashed && !badge->written);
    ENDS("runs", FINE, 0);
    ENDS("again", CRASH, 0);
    ENDS("launcher", CRASH, 0);
    ENDS("runs", FINE, 0);
    ENDS("again", CRASH, 0);
    ENDS("launcher", HANG, 0);
    ENDS("runs", FINE, 0);

    // Another app of the kit starts after the fault: not its report
    CHECK(file_has(path, "stalled"));
    ENDS("again", HANG, 0);
    ENDS("runs", FINE, 0xffff);
    CHECK(!badge->crashed && !badge->written);
    ENDS("again", CRASH, 0);
    ENDS("runs", FINE, 0xffff);
    ENDS("again", STALL, 0);
    ENDS("runs", FINE, 0xffff);
    CHECK(!badge->crashed && !badge->written && file_has(path, "stalled"));

    // No card: no report, and still the launcher
    snprintf(path, sizeof(path), "%s/none/crash.txt", argv[1]);
    ENDS("again", HANG, 0);
    ENDS("launcher", FINE, 0);
    CHECK(badge->crashed && !badge->written);
    ENDS("runs", FINE, 0);

    // A name without a dot, in a folder with one
    char name[250], folder[220];
    snprintf(folder, sizeof(folder), "%s/a.b", argv[1]);
    mkdir(folder, 0777);
    snprintf(path, sizeof(path), "%s/a.b/crash", argv[1]);
    for (int i = 0; i < 2; i++) {
        ENDS("again", HANG, 0);
        ENDS("launcher", FINE, 0);
    }
    snprintf(name, sizeof(name), "%s.old", path);
    CHECK(badge->written && file_has(path, "hung") && file_has(name, "hung"));

    if (failures == 0) {
        puts("tpk_crashlog: passed");
    }
    return failures != 0;
}
