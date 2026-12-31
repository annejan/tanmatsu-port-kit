// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// tpk_heartbeat on a PC: the app's own lines in the test record, and the least
// free heap in the heartbeat's line (test/run.sh, for ESP-IDF v6.1 and v6.0).

#include <assert.h>
#include <setjmp.h>

#include "../src/tpk_heartbeat.c"

static jmp_buf beat_end;
static int     beats_left;

// The heartbeat's task waits before each line: it ends here after its lines.
void vTaskDelay(TickType_t ticks) {
    (void)ticks;
    timer_now_us += 1000000;
    if (beats_left-- == 0) {
        longjmp(beat_end, 1);
    }
}

// One line of the heartbeat goes to the record: the least internal RAM in it.
static unsigned least_internal(const char* path) {
    char     text[600];
    unsigned least = 0;
    assert(remove(path) == 0);
    beats_left = 1;
    if (setjmp(beat_end) == 0) {
        beat_task_entry(NULL);
    }
    FILE* f = fopen(path, "r");
    assert(f != NULL && fgets(text, sizeof(text), f) != NULL);
    fclose(f);
    const char* at = strstr(text, "(least ");
    assert(at != NULL && sscanf(at, "(least %u", &least) == 1);
    return least;
}

int main(int argc, char** argv) {
    assert(argc == 2);
    char path[256], result[1500], want[4000], got[4000];
    snprintf(path, sizeof(path), "%s/r.txt", argv[1]);
    memset(result, 'x', sizeof(result) - 1);
    result[sizeof(result) - 1] = '\0';

    // Without a record a note writes nothing
    tpk_heartbeat_note("before the record");
    assert(fopen(path, "r") == NULL);

    assert(heap_least_starts == 0);  // an app without a heartbeat keeps ESP-IDF's count
    assert(tpk_heartbeat_record(path));

    // The pool that ESP-IDF v6.1 adds late is not missing from the least value.
    // The count starts once: another period must not forget the lowest value.
    const unsigned least = least_internal(path);
    tpk_heartbeat_start(2);
    tpk_heartbeat_start(5);
    const int  starts = ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(6, 1, 0) ? 1 : 0;
    const bool counts = least == heap_caps_get_free_size(MALLOC_CAP_INTERNAL) && heap_least_starts == starts;
    if (!counts) {
        printf("least internal %u, the count started %d times, want %d\n", least, heap_least_starts, starts);
    }

    // A record of its own for the notes, at the time of the first
    timer_now_us = 1234000;
    assert(remove(path) == 0 && tpk_heartbeat_record(path));
    tpk_heartbeat_note("picture %d saved", 7);
    tpk_heartbeat_note("%s, underruns %d", result, 12);  // the end of a long line counts
    tpk_heartbeat_quit();
    tpk_heartbeat_note("after the quit");

    FILE* f = fopen(path, "r");
    assert(f != NULL && fgets(got, sizeof(got), f) != NULL && strncmp(got, "start: test 1.0", 15) == 0);
    got[fread(got, 1, sizeof(got) - 1, f)] = '\0';
    fclose(f);
    snprintf(want, sizeof(want),
             "1234 ms: picture 7 saved\n1234 ms: %s, underruns 12\n1234 ms: quitting to the launcher\n", result);
    const bool good = strcmp(got, want) == 0;
    if (!good) {
        printf("got %zu characters, want %zu:\n%.300s\n", strlen(got), strlen(want), got);
    }
    remove(path);  // the next build of this test starts without a record
    puts(good && counts ? "tpk_heartbeat: passed" : "tpk_heartbeat: FAILED");
    return !(good && counts);
}
