// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: BSD-2-Clause
//
// The volume that the player set in the launcher (tpk_audio.h).
//
// The launcher (tanmatsu-launcher, main/global_event_handler.c) keeps two,
// for the speaker and for headphones, in its own settings: NVS, namespace
// "system". They go to the codec as they are, because the same number is the
// same loudness there and here. Up to its v0.2.6 the launcher had a badge-bsp
// that wrote 1.8 steps a percent to the codec's register; since v0.2.7, and in
// every badge-bsp that the kit takes (2.0.3 and later), it is 1.785. That is
// one step of 0.5 dB at most, over the whole scale.

#include <stdbool.h>
#include <stdint.h>
#include "bsp/input.h"
#include "esp_err.h"
#include "esp_log.h"
#include "esp_memory_utils.h"
#include "nvs.h"
#include "tpk_audio.h"

static const char* TAG = "tpk-audio";

enum {
    SPEAKER,
    HEADPHONES
};

static uint8_t volumes[2] = {TPK_AUDIO_LAUNCHER_DEFAULT, TPK_AUDIO_LAUNCHER_DEFAULT};

static void read_volumes(void) {
    nvs_handle_t nvs;
    // The cache is off while NVS reads the flash chip. A stack in PSRAM is
    // out of reach then, and the crash that follows does not say why.
    if (esp_ptr_external_ram(__builtin_frame_address(0))) {
        ESP_LOGE(TAG, "The launcher's volume cannot be read from a task with its stack in PSRAM: call it in app_main()");
        return;
    }
    const esp_err_t res = nvs_open("system", NVS_READONLY, &nvs);
    if (res != ESP_OK) {
        // As on a badge whose launcher never kept a setting
        ESP_LOGW(TAG, "No settings of the launcher: %s", esp_err_to_name(res));
        return;
    }
    static const char* const keys[2] = {"speaker.volume", "hp.volume"};
    for (int i = 0; i < 2; i++) {
        uint8_t value;
        if (nvs_get_u8(nvs, keys[i], &value) == ESP_OK) {
            volumes[i] = value > 100 ? 100 : value;  // (0 is silence, and a value like any other)
        }
    }
    nvs_close(nvs);
}

int tpk_audio_launcher_volume(void) {
    // Once, also when it fails: a later call may come from any task
    static bool read = false;
    if (!read) {
        read = true;
        read_volumes();
    }
    bool phones = false;
    if (bsp_input_read_action(BSP_INPUT_ACTION_TYPE_AUDIO_JACK, &phones) != ESP_OK) {
        phones = false;
    }
    const int volume = volumes[phones ? HEADPHONES : SPEAKER];
    ESP_LOGI(TAG, "The launcher's volume for the %s: %d", phones ? "headphones" : "speaker", volume);
    return volume;
}
