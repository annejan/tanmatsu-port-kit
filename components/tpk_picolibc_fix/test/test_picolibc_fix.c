// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// The repair against a model of picolibc's file buffer, put in by the linker
// as on the badge (test/run.sh). The proof with the library itself is the
// example's test `faults` on the badge.
#include <stdlib.h>
#include <string.h>

#include "model.h"

static int bad;

static void check(const char* what, int good) {
    if (!good) {
        printf("  wrong: %s\n", what);
        bad++;
    }
}

int main(void) {
    enum { SIZE = 128 };
    char guarded[SIZE + 1], sent[4096];
    for (size_t i = 0; i < sizeof(sent); i++) {
        sent[i] = (char)(i * 7 + 1);
    }

    // Every length before the put, so also those that fill the buffer
    for (int before = 1; before <= 3 * SIZE; before++) {
        struct __file_bufio bf = {.buf = guarded, .size = SIZE};
        guarded[SIZE]          = 0x55;
        card_len               = 0;
        for (int i = 0; i < before; i++) {
            small_fwrite(sent + i, 1, &bf);
        }
        const int put = __bufio_put(sent[before], (FILE*)&bf);
        check("the result of a put", put == (unsigned char)sent[before]);
        small_fwrite(sent + before + 1, 40, &bf);
        __bufio_flush_locked((FILE*)&bf);
        check("the byte behind the buffer", guarded[SIZE] == 0x55);
        check("what is in the file", card_len == (size_t)before + 41 && memcmp(card, sent, card_len) == 0);
    }

    // A full card: the put says so
    struct __file_bufio bf = {.buf = guarded, .size = SIZE};
    card_len               = 0;
    card_room              = 100;
    small_fwrite(sent, SIZE, &bf);
    check("a put with a full card", __bufio_put('x', (FILE*)&bf) == _FDEV_ERR);
    check("the byte behind the buffer, with a full card", guarded[SIZE] == 0x55);

    puts(bad ? "tpk_picolibc_fix: FAILED" : "tpk_picolibc_fix: passed");
    return bad != 0;
}
