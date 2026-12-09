// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// A ring of stereo frames between a game that makes sound per frame (an
// emulator, a console-style engine) and the codec, which keeps time. The
// game writes each frame's sound and waits while the ring is above the high
// mark; the audio task (tpk_audio) drains it. The codec's real rate is
// measured at the start, because on the badge it is not the rate asked for
// and it changes from boot to boot (32000 asked: 31979, 31970 and 34080 Hz
// measured on three boots).

#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/// Mixes `frames` interleaved stereo int16 frames into `samples`.
typedef void (*tpk_audio_ring_mix_cb_t)(int16_t* samples, int frames);

/// Start the audio task (tpk_audio_start()) with the ring as its source.
esp_err_t tpk_audio_ring_start(void);

/// Count the frames the codec takes for about a second, while it plays
/// silence, and return its real rate: mix and pace at that. Blocks about
/// 1.2 s. Logs "Codec asked for N Hz, measured M Hz, mixing at R Hz". A
/// measurement more than 25% off the asked rate is not used.
uint32_t tpk_audio_ring_measure_rate(void);

/// The rate from tpk_audio_ring_measure_rate(), or the asked rate before it.
uint32_t tpk_audio_ring_rate(void);

/// Copy `frames` stereo frames into the ring, waiting for room above the
/// high mark (CONFIG_TPK_AUDIO_RING_HIGH). The wait paces the game.
void tpk_audio_ring_write(const int16_t* samples, uint32_t frames);

/// As tpk_audio_ring_write(), but `mix` makes the samples, a chunk at a time.
void tpk_audio_ring_mix(tpk_audio_ring_mix_cb_t mix, uint32_t frames);

/// Stereo frames waiting in the ring.
uint32_t tpk_audio_ring_level(void);

/// True below the low mark (CONFIG_TPK_AUDIO_RING_LOW): skip drawing the
/// next frame so that the sound catches up.
bool tpk_audio_ring_low(void);

/// Times the codec found the ring empty (the last sample is held then), and
/// stereo frames it took since the start.
void tpk_audio_ring_stats(uint32_t* underruns, uint32_t* consumed);

#ifdef __cplusplus
}
#endif
