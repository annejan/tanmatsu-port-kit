// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: BSD-2-Clause

#pragma once

#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

#include "sdkconfig.h"

/// The rate the codec is asked for (Kconfig, 44100 by default). The badge's
/// codec can run at another rate: tpk_audio_ring measures it.
#define TPK_AUDIO_SAMPLE_RATE CONFIG_TPK_AUDIO_SAMPLE_RATE

/// Fills `frames` interleaved stereo int16 frames. Called from the audio task.
typedef void (*tpk_audio_fill_cb_t)(int16_t* samples, int frames);

/// Start a task on core 1 that pulls from `fill` and feeds the codec, and
/// switch the speaker's amplifier on. At volume 0 the amplifier stays off until
/// tpk_audio_set_volume() gets more than 0.
esp_err_t tpk_audio_start(tpk_audio_fill_cb_t fill);

/// Stop the task (waits up to 500 ms) and the amplifier. Call before a restart
/// to the launcher: a restart while I2S plays can leave the badge on a
/// light-blue screen.
void tpk_audio_stop(void);

/// Hardware volume, 0-100. A return to 0 leaves the amplifier on.
void tpk_audio_set_volume(int percent);
int  tpk_audio_get_volume(void);

/// What the launcher itself plays at while the player never set a volume there
/// (since its v0.2.7; 50 before).
#define TPK_AUDIO_LAUNCHER_DEFAULT 100

/// The volume that the player set in the launcher for what is plugged in now,
/// headphones or the speaker: the volume for a game to start with when the
/// player has set none in the game. 0 is silence, not "no value"; without a
/// value it is TPK_AUDIO_LAUNCHER_DEFAULT. It sets nothing itself:
///
///     tpk_audio_set_volume(saved >= 0 ? saved : tpk_audio_launcher_volume());
///
/// Make the first call in app_main(), after nvs_flash_init() and
/// bsp_device_initialize(). It reads the flash chip, which a task with its
/// stack in PSRAM must not do; there it logs an error and gives the default.
/// Later calls read only the headphone jack, so they may come from any task,
/// such as after a BSP_INPUT_ACTION_TYPE_AUDIO_JACK event. Not from an
/// interrupt.
int tpk_audio_launcher_volume(void);

#ifdef __cplusplus
}
#endif
