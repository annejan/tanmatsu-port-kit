// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
#pragma once
#include <stdint.h>
typedef struct { uint8_t custom[256]; } rtc_retain_mem_t;
rtc_retain_mem_t* bootloader_common_get_rtc_retain_mem(void);  // the test's own: it holds the app to start
