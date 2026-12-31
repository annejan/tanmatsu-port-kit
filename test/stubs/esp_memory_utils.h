// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
#pragma once
#include <stdbool.h>
bool esp_ptr_byte_accessible(const void* p);  // the test's own: it knows what memory there is
bool esp_ptr_executable(const void* p);
bool esp_ptr_external_ram(const void* p);
