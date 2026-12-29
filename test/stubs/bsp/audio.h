// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
// The badge's sound as the test plays it: the functions are the test's own.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "driver/i2s_common.h"
#include "esp_err.h"
esp_err_t bsp_audio_get_i2s_handle(i2s_chan_handle_t* out_handle);
esp_err_t bsp_audio_set_rate(uint32_t rate);
esp_err_t bsp_audio_set_volume(float percentage);
esp_err_t bsp_audio_set_amplifier(bool enable);
