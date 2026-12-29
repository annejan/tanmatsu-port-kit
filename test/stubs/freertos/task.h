// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
#pragma once
#include "freertos/FreeRTOS.h"
typedef void* TaskHandle_t;
typedef void (*TaskFunction_t)(void*);
// A test that needs a task runs its function itself.
static inline BaseType_t xTaskCreatePinnedToCore(TaskFunction_t function, const char* name, uint32_t stack, void* arg,
                                                 UBaseType_t priority, TaskHandle_t* task, BaseType_t core) {
    (void)function, (void)name, (void)stack, (void)arg, (void)priority, (void)core;
    if (task != NULL) {
        *task = (TaskHandle_t)1;
    }
    return pdPASS;
}
void vTaskDelay(TickType_t ticks);  // the test's own
static inline TickType_t xTaskGetTickCount(void) { return 0; }
static inline void xTaskNotifyGive(TaskHandle_t task) { (void)task; }
static inline uint32_t ulTaskNotifyTake(BaseType_t clear, TickType_t time) { (void)clear, (void)time; return 0; }
static inline void vTaskDelete(TaskHandle_t task) { (void)task; }
static inline UBaseType_t uxTaskGetStackHighWaterMark(TaskHandle_t task) { (void)task; return 1000; }
static inline const char* pcTaskGetName(TaskHandle_t task) { (void)task; return "main"; }
typedef enum { eRunning, eReady, eBlocked, eSuspended, eDeleted } eTaskState;
eTaskState eTaskGetState(TaskHandle_t task);  // the test's own
