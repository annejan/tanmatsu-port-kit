// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
#pragma once
typedef struct {
    int         core;
    const char* reason;
    const void* frame;
} panic_info_t;
