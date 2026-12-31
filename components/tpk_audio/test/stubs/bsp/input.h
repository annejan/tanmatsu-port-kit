// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
// The headphone jack as the test plugs it: the function is the test's own.
#pragma once
#include <stdbool.h>
#include "esp_err.h"
typedef enum { BSP_INPUT_ACTION_TYPE_AUDIO_JACK } bsp_input_action_type_t;
esp_err_t bsp_input_read_action(bsp_input_action_type_t action, bool* out_state);
