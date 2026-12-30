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
typedef enum { eSetValueWithOverwrite } eNotifyAction;
static inline void xTaskNotify(TaskHandle_t task, uint32_t value, eNotifyAction action) { (void)task, (void)value, (void)action; }
static inline void vTaskDelete(TaskHandle_t task) { (void)task; }
static inline UBaseType_t uxTaskGetStackHighWaterMark(TaskHandle_t task) { (void)task; return 1000; }
static inline const char* pcTaskGetName(TaskHandle_t task) { (void)task; return "main"; }
typedef enum { eRunning, eReady, eBlocked, eSuspended, eDeleted } eTaskState;
eTaskState eTaskGetState(TaskHandle_t task);  // the test's own
// For the stall record: the task's name, state and saved context
#define configMAX_PRIORITIES 25
typedef struct {
    TaskHandle_t xHandle;
    const char*  pcTaskName;
    eTaskState   eCurrentState;
} TaskStatus_t;
UBaseType_t uxTaskGetSystemState(TaskStatus_t* status, UBaseType_t size, uint32_t* time);  // the test's own
UBaseType_t uxTaskGetNumberOfTasks(void);
TaskHandle_t xTaskGetCurrentTaskHandle(void);
static inline TaskHandle_t xTaskGetCurrentTaskHandleForCore(BaseType_t core) { (void)core; return xTaskGetCurrentTaskHandle(); }
static inline BaseType_t xTaskGetCoreID(TaskHandle_t task) { (void)task; return 0; }
