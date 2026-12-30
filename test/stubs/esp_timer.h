// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
#pragma once
#include <stdint.h>
static inline int64_t esp_timer_get_time(void) { return 1234000; }
typedef void* esp_timer_handle_t;
typedef struct {
    void (*callback)(void*);
    const char* name;
} esp_timer_create_args_t;
int esp_timer_create(const esp_timer_create_args_t* args, esp_timer_handle_t* timer);  // the test's own
int esp_timer_start_periodic(esp_timer_handle_t timer, uint64_t us);
int esp_timer_stop(esp_timer_handle_t timer);
int esp_timer_delete(esp_timer_handle_t timer);
