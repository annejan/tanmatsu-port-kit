// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// tpk_heartbeat on a PC: the app's own lines in the test record (test/run.sh).

#include <assert.h>

#include "../src/tpk_heartbeat.c"

void vTaskDelay(TickType_t ticks) {
    (void)ticks;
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

    assert(tpk_heartbeat_record(path));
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
    puts(good ? "tpk_heartbeat: passed" : "tpk_heartbeat: FAILED");
    return !good;
}
