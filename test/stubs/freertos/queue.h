// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
#pragma once
#include "freertos/FreeRTOS.h"
typedef void* QueueHandle_t;
QueueHandle_t xQueueCreate(UBaseType_t length, UBaseType_t size);  // the test's own
BaseType_t    xQueueReceive(QueueHandle_t queue, void* item, TickType_t time);
BaseType_t    xQueueSend(QueueHandle_t queue, const void* item, TickType_t time);
