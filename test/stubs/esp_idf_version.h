// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
// ESP-IDF v6.1.1, or v6.0.2 with -DTEST_IDF_V60.
#pragma once
#define ESP_IDF_VERSION_VAL(major, minor, patch) (((major) << 16) | ((minor) << 8) | (patch))
#ifdef TEST_IDF_V60
#define ESP_IDF_VERSION ESP_IDF_VERSION_VAL(6, 0, 2)
#else
#define ESP_IDF_VERSION ESP_IDF_VERSION_VAL(6, 1, 1)
#endif
