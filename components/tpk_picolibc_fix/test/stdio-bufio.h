// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// For the test on the PC: what the repair uses of picolibc's header.
#pragma once
#include <stdio.h>
#define __STDIO_LOCKING
#define __SWR     2
#define _FDEV_ERR (-1)
struct __file_bufio {
    char* buf;
    int   size, len;
    int   dir;
};
int __bufio_put(char c, FILE* f);
int __bufio_flush_locked(FILE* f);
