// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
// The heap of ESP-IDF on the PC's: every kind of memory is the same, so the
// address sanitizer watches each block. A test sets heap_is_full.
#pragma once
#include <stddef.h>
#include <stdlib.h>
#define MALLOC_CAP_8BIT     1
#define MALLOC_CAP_SPIRAM   2
#define MALLOC_CAP_INTERNAL 4
__attribute__((unused)) static int heap_is_full;
static inline void* heap_caps_malloc(size_t size, unsigned caps) { (void)caps; return heap_is_full ? NULL : malloc(size); }
static inline void  heap_caps_free(void* block) { free(block); }
static inline size_t heap_caps_get_free_size(unsigned caps) { return caps == MALLOC_CAP_INTERNAL ? 300000 : 30000000; }
static inline size_t heap_caps_get_minimum_free_size(unsigned caps) { return heap_caps_get_free_size(caps); }
static inline size_t heap_caps_get_largest_free_block(unsigned caps) { return heap_caps_get_free_size(caps); }
static inline void* heap_caps_calloc(size_t count, size_t size, unsigned caps) { (void)caps; return heap_is_full ? NULL : calloc(count, size); }
