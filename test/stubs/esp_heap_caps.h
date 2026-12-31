// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
// The heap of ESP-IDF on the PC's: every kind of memory is the same, so the
// address sanitizer watches each block. A test sets heap_is_full.
#pragma once
#include <stddef.h>
#include <stdlib.h>
#include "esp_idf_version.h"
#include "sdkconfig.h"
#define MALLOC_CAP_8BIT     1
#define MALLOC_CAP_SPIRAM   2
#define MALLOC_CAP_INTERNAL 4
__attribute__((unused)) static int heap_is_full;
static inline void* heap_caps_malloc(size_t size, unsigned caps) { (void)caps; return heap_is_full ? NULL : malloc(size); }
static inline void  heap_caps_free(void* block) { free(block); }
static inline size_t heap_caps_get_free_size(unsigned caps) { return caps == MALLOC_CAP_INTERNAL ? 300000 : 30000000; }
// The least internal RAM lacks the pool that v6.1 adds after the start, until
// the count starts again.
#if ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(6, 1, 0)
__attribute__((unused)) static size_t heap_least_lacks = CONFIG_SPIRAM_MALLOC_RESERVE_INTERNAL;
#else
__attribute__((unused)) static size_t heap_least_lacks = 0;
#endif
__attribute__((unused)) static int heap_least_starts;
static inline size_t heap_caps_get_minimum_free_size(unsigned caps) { return heap_caps_get_free_size(caps) - (caps == MALLOC_CAP_INTERNAL ? heap_least_lacks : 0); }
static inline int heap_caps_monitor_local_minimum_free_size_start(void) { heap_least_starts++; heap_least_lacks = 0; return 0; }
static inline size_t heap_caps_get_largest_free_block(unsigned caps) { return heap_caps_get_free_size(caps); }
static inline void* heap_caps_calloc(size_t count, size_t size, unsigned caps) { (void)caps; return heap_is_full ? NULL : calloc(count, size); }
