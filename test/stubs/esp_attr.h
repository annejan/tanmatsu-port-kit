// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
// The RTC memory is a section of its own, which a test can keep in a file from
// one start to the next: from __start_rtc_noinit to __stop_rtc_noinit.
#pragma once
#define RTC_NOINIT_ATTR __attribute__((section("rtc_noinit")))
#define DRAM_ATTR
#define IRAM_ATTR
