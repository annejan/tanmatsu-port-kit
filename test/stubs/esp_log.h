// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
#pragma once
#include <stdarg.h>
#include <stdio.h>
typedef int (*vprintf_like_t)(const char*, va_list);
static inline vprintf_like_t esp_log_set_vprintf(vprintf_like_t function) { (void)function; return vprintf; }
#define ESP_LOGI(tag, ...) do { if (0) { (void)(tag); printf(__VA_ARGS__); } } while (0)
#define ESP_LOGW(tag, ...) do { if (0) { (void)(tag); printf(__VA_ARGS__); } } while (0)
#define ESP_LOGE(tag, ...) do { if (0) { (void)(tag); printf(__VA_ARGS__); } } while (0)
#define ESP_LOGD ESP_LOGI
#define ESP_LOG_BUFFER_HEX(tag, data, size) ((void)(data), (void)(size))
