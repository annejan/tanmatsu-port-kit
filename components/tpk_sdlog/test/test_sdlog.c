// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: BSD-2-Clause
//
// tpk_sdlog on a PC: what a line looks like in the file (test/run.sh).

#include <assert.h>

#include "../src/tpk_sdlog.c"

void vTaskDelay(TickType_t ticks) {
    (void)ticks;
}

static char  path[256];
static FILE* nowhere;

// Logs one line, then a short one, and gives what is in the file.
static const char* logged(const char* format, const char* text) {
    static char got[8192];
    tpk_sdlog_start(path, NULL);
    assert(log_file != NULL);
    console = nowhere;
    tpk_sdlog_printf(format, text);
    tpk_sdlog_printf("I next\n");
    tpk_sdlog_flush();
    fclose(log_file);
    log_file = NULL;
    writer   = NULL;
    FILE* f = fopen(path, "r");
    got[fread(got, 1, sizeof(got) - 1, f)] = '\0';
    fclose(f);
    return got;
}

static int bad;

static void check(const char* what, const char* got, const char* want) {
    if (strcmp(got, want) != 0) {
        printf("%s:\n  got  %zu characters ...%s\n  want %zu characters ...%s\n", what, strlen(got),
               strlen(got) > 60 ? got + strlen(got) - 60 : got, strlen(want),
               strlen(want) > 60 ? want + strlen(want) - 60 : want);
        bad++;
    }
}

int main(int argc, char** argv) {
    assert(argc == 2);
    snprintf(path, sizeof(path), "%s/log.txt", argv[1]);
    nowhere = fopen("/dev/null", "w");
    static char text[3000], want[4000];
    memset(text, 'x', sizeof(text) - 1);

    // Lengths around the buffer on the stack, and a heartbeat with a note
    static const int lengths[] = {1, 250, 251, 252, 253, 254, 255, 256, 330, 1000, 1019, 1020};
    for (size_t i = 0; i < sizeof(lengths) / sizeof(lengths[0]); i++) {
        text[lengths[i]] = '\0';
        snprintf(want, sizeof(want), "I %s\nI next\n", text);
        check("a line that fits", logged("I %s\n", text), want);
        text[lengths[i]] = 'x';
    }

    // Longer than the longest line: cut, marked, and still a line of its own
    snprintf(want, sizeof(want), "I %.*s [cut]\nI next\n", LONG_LINE_SIZE - 1 - 2 - 7, text);
    check("a line that is cut", logged("I %s\n", text), want);
    // The caller ends this line later: no line end of ours
    snprintf(want, sizeof(want), "I %.*s [cut]I next\n", LONG_LINE_SIZE - 1 - 2 - 6, text);
    check("a part of a line that is cut", logged("I %s", text), want);

    // No memory for a long line: cut to what the stack holds
    heap_is_full = 1;
    snprintf(want, sizeof(want), "I %.*s [cut]\nI next\n", LINE_SIZE - 1 - 2 - 7, text);
    check("a line that is cut, with the memory full", logged("I %s\n", text), want);
    heap_is_full = 0;

    free(ring);
    fclose(nowhere);
    puts(bad ? "tpk_sdlog: FAILED" : "tpk_sdlog: passed");
    return bad != 0;
}
