// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
#pragma once
#include <stdio.h>
typedef struct {
    char version[32], project_name[32], time[16], date[16];
} esp_app_desc_t;
static inline const esp_app_desc_t* esp_app_get_description(void) {
    static const esp_app_desc_t app = {"1.0", "test", "12:00:00", "Dec 29 2026"};
    return &app;
}
static inline int esp_app_get_elf_sha256(char* text, size_t size) { return snprintf(text, size, "0123abcd"); }
