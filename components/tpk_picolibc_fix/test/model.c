// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// The steps of picolibc 1.8.10's file buffer that make the fault, written
// anew: a put stores first and looks at the size after it, and a small
// fwrite() leaves a buffer full that it filled to the last byte.
#include <string.h>

#include "model.h"

char   card[4096];  // what was written
size_t card_len, card_room = sizeof(card);

int __bufio_flush_locked(FILE* f) {
    struct __file_bufio* bf   = (struct __file_bufio*)f;
    const int            fits = (size_t)bf->len <= card_room - card_len;
    if (fits) {
        memcpy(card + card_len, bf->buf, (size_t)bf->len);
        card_len += (size_t)bf->len;
    }
    bf->len = 0;
    return fits ? 0 : _FDEV_ERR;
}

int __bufio_put(char c, FILE* f) {
    struct __file_bufio* bf = (struct __file_bufio*)f;
    bf->dir                 = __SWR;
    bf->buf[bf->len++]      = c;
    if (bf->len >= bf->size && __bufio_flush_locked(f) < 0) {
        return _FDEV_ERR;
    }
    return (unsigned char)c;
}

void small_fwrite(const char* from, int bytes, struct __file_bufio* bf) {
    bf->dir = __SWR;
    while (bytes > 0) {
        if (bf->len == bf->size) {
            __bufio_flush_locked((FILE*)bf);
        }
        const int now = bytes < bf->size - bf->len ? bytes : bf->size - bf->len;
        memcpy(bf->buf + bf->len, from, (size_t)now);
        bf->len += now;
        from += now;
        bytes -= now;
    }
}
