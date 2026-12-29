// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// tpk_profiler on a PC: a task that ends while it is sampled (test/run.sh).
// The test is the scheduler: each vTaskDelay() of the sampler is a step of
// the sampled task. Memory that is not there is a page that cannot be read.

#include <assert.h>
#include <stdlib.h>
#include <sys/mman.h>

#include "../src/tpk_profiler.c"

#define CODE  0x40001234u
#define PSRAM 0x48001234u

static char*      memory;  // two pages, and a third that cannot be read
static size_t     page;
static void*      tcb[4];  // the first word points at the saved registers
static eTaskState state;
static int        step;
static int        ends_at;       // the step at which the task ends
static void*      then_points;   // what the freed control block then holds
static eTaskState then_state;

bool esp_ptr_byte_accessible(const void* p) {
    return (const char*)p >= memory && (const char*)p < memory + 2 * page;
}

eTaskState eTaskGetState(TaskHandle_t task) {
    assert(task == (TaskHandle_t)tcb);
    return state;
}

void vTaskDelay(TickType_t ticks) {
    assert(ticks == 10);
    step++;
    if (step == ends_at) {
        tcb[0] = then_points;
        state  = then_state;
    }
    if (step == 10) {
        running = false;
    }
}

// Ten steps of a task whose stack ends `room` bytes before the end of the
// memory; gives how many samples there are.
static int samples_of(size_t room) {
    memset(memory, 0, 2 * page);
    uint32_t* top = (uint32_t*)(memory + 2 * page - room);
    top[-1]       = CODE;
    top[-2]       = PSRAM;
    RvExcFrame* frame = (RvExcFrame*)(top - 8) - 1;
    frame->mepc       = CODE + 4;
    frame->ra         = CODE + 8;
    tcb[0]            = frame;
    state             = eBlocked;
    step              = 0;
    tpk_profiler_start(tcb, 0);
    assert(running);
    sample_task(NULL);
    const int n = count;
    for (int i = 0; i < n; i++) {
        assert(samples[i].pc == CODE + 4 && samples[i].ra == CODE + 8 && samples[i].state == eBlocked);
        assert(samples[i].stack[0] == PSRAM && samples[i].stack[1] == CODE);
    }
    free(samples);
    samples = NULL;
    return n;
}

static int bad;

static void check(const char* what, int got, int want) {
    if (got != want) {
        printf("  %s: %d samples, want %d\n", what, got, want);
        bad++;
    }
}

int main(void) {
    page   = 65536;
    memory = mmap(NULL, 3 * page, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    assert(memory != MAP_FAILED && mprotect(memory + 2 * page, page, PROT_NONE) == 0);
    tpk_profiler_code_range((void*)(uintptr_t)PSRAM, (void*)(uintptr_t)(PSRAM + 4));

    ends_at = 0;
    check("a task that stays", samples_of(page), 10);
    check("a second profile starts at nothing", samples_of(page), 10);
    check("a stack at the end of the memory", samples_of(0), 10);

    // The task ends before the fifth sample. Its control block is free
    // memory: the heap's own pointer, or nonsense, is in its first word.
    ends_at     = 5;
    then_state  = eDeleted;
    then_points = memory;
    check("a task that ended", samples_of(page), 4);
    then_state  = eReady;
    then_points = (void*)(uintptr_t)0xfefefefe;
    check("a task that ended, its memory filled", samples_of(page), 4);
    then_points = NULL;
    check("a task that ended, its memory cleared", samples_of(page), 4);
    then_points = memory + 2 * page - 8;
    check("a task that ended, a pointer to the last bytes", samples_of(page), 4);

    puts(bad ? "tpk_profiler: FAILED" : "tpk_profiler: passed");
    return bad != 0;
}
