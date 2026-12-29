// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
#pragma once
#include <stdarg.h>
#include <stdio.h>
typedef int (*vprintf_like_t)(const char*, va_list);
static inline vprintf_like_t esp_log_set_vprintf(vprintf_like_t function) { (void)function; return vprintf; }
#define ESP_LOGI(tag, ...) ((void)(tag))
#define ESP_LOGW(tag, ...) ((void)(tag))
#define ESP_LOGE(tag, ...) ((void)(tag))
