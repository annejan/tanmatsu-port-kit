// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
// FreeRTOS with one task, the test: a lock is free and nothing waits.
#pragma once
#include <stddef.h>
#include <stdint.h>
typedef int      BaseType_t;
typedef unsigned UBaseType_t;
typedef uint32_t TickType_t;
typedef int      portMUX_TYPE;
#define pdPASS                       1
#define pdTRUE                       1
#define portMAX_DELAY                0xFFFFFFFFu
#define portMUX_INITIALIZER_UNLOCKED 0
#define pdMS_TO_TICKS(ms)            ((TickType_t)(ms))
#define taskENTER_CRITICAL(mux)      ((void)(mux))
#define taskEXIT_CRITICAL(mux)       ((void)(mux))
static inline BaseType_t xPortInIsrContext(void) { return 0; }
