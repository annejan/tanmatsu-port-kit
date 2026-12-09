// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// See tpk_audio_ring.h. tanmatsu-port-kit: the sound ring and
// measure_codec_rate() of tanmatsu-snes components/snes/port/snes_port.c
// (803052a), with the emulator's mixer call replaced by a copy or a callback
// and the sizes from Kconfig (TPK_AUDIO_RING_*). GPL-3.0-or-later, as that
// file: a port under a permissive licence cannot use this component.

#include "tpk_audio_ring.h"

#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "sdkconfig.h"
#include "tpk_audio.h"

static char const TAG[] = "tpk_audio_ring";

// Stereo frames. In the SNES port about 4 frames of sound may wait in the
// ring: 70 ms. With 600 as the low mark (build 2), a Mario Kart race ran the
// ring dry 45 times in 5 s: the audio task takes 512 frames at once.
#define RING_FRAMES CONFIG_TPK_AUDIO_RING_FRAMES  // 4096
#define RING_HIGH   CONFIG_TPK_AUDIO_RING_HIGH    // 2200: the game waits above this
#define RING_LOW    CONFIG_TPK_AUDIO_RING_LOW     // 1100: below this, the next frame is not drawn
#define MIX_CHUNK   512

static int16_t           ring[RING_FRAMES * 2];  // internal RAM (.bss)
static volatile uint32_t ring_head;              // written by the game
static volatile uint32_t ring_tail;              // written by the audio task
static SemaphoreHandle_t ring_space;
static volatile uint32_t underruns;
static volatile uint32_t consumed;     // stereo frames the codec took, for its real rate
static volatile int64_t  consumed_us;  // when `consumed` last grew
static portMUX_TYPE      consumed_lock = portMUX_INITIALIZER_UNLOCKED;

// The rate the codec really runs at. Asked for 32000 Hz, the first SNES run
// on the badge drained 34130 frames a second (16/15 of it): the game ran 6.5%
// fast and high. So the rate is measured at the start, and the game mixes at
// that.
static uint32_t out_rate = TPK_AUDIO_SAMPLE_RATE;

static uint32_t ring_fill(void) {
    return ring_head - ring_tail;
}

static void audio_fill(int16_t* samples, int frames) {
    uint32_t tail = ring_tail;
    uint32_t have = ring_head - tail;
    int      i    = 0;
    for (; i < frames && have > 0; i++, have--, tail++) {
        const uint32_t at  = (tail % RING_FRAMES) * 2;
        samples[i * 2]     = ring[at];
        samples[i * 2 + 1] = ring[at + 1];
    }
    ring_tail         = tail;
    const int64_t now = esp_timer_get_time();
    taskENTER_CRITICAL(&consumed_lock);
    consumed += (uint32_t)frames;
    consumed_us = now;
    taskEXIT_CRITICAL(&consumed_lock);
    if (i < frames) {
        // Behind: hold the last sample rather than click to zero.
        const int16_t l = i > 0 ? samples[i * 2 - 2] : 0;
        const int16_t r = i > 0 ? samples[i * 2 - 1] : 0;
        for (; i < frames; i++) {
            samples[i * 2]     = l;
            samples[i * 2 + 1] = r;
        }
        underruns++;
    }
    xSemaphoreGive(ring_space);
}

static int16_t mix[MIX_CHUNK * 2];

// Puts `n` frames (at most MIX_CHUNK) into the ring, waiting for room when it
// is above the high mark.
static void put(const int16_t* samples, uint32_t n) {
    while (ring_fill() + n > RING_HIGH) {
        xSemaphoreTake(ring_space, pdMS_TO_TICKS(50));
    }
    uint32_t head = ring_head;
    for (uint32_t i = 0; i < n; i++, head++) {
        const uint32_t at = (head % RING_FRAMES) * 2;
        ring[at]          = samples[i * 2];
        ring[at + 1]      = samples[i * 2 + 1];
    }
    ring_head = head;
}

void tpk_audio_ring_mix(tpk_audio_ring_mix_cb_t mix_cb, uint32_t frames) {
    while (frames > 0) {
        const uint32_t n = frames < MIX_CHUNK ? frames : MIX_CHUNK;
        mix_cb(mix, (int)n);
        put(mix, n);
        frames -= n;
    }
}

void tpk_audio_ring_write(const int16_t* samples, uint32_t frames) {
    while (frames > 0) {
        const uint32_t n = frames < MIX_CHUNK ? frames : MIX_CHUNK;
        put(samples, n);
        samples += n * 2;
        frames -= n;
    }
}

esp_err_t tpk_audio_ring_start(void) {
    if (ring_space == NULL) {
        ring_space = xSemaphoreCreateBinary();
        if (ring_space == NULL) {
            return ESP_ERR_NO_MEM;
        }
    }
    return tpk_audio_start(audio_fill);
}

// The frames the audio task had handed over, and when, read as a pair.
static void consumed_now(uint32_t* frames, int64_t* us) {
    taskENTER_CRITICAL(&consumed_lock);
    *frames = consumed;
    *us     = consumed_us;
    taskEXIT_CRITICAL(&consumed_lock);
}

// Counts the frames the audio task hands to the codec for about a second,
// while it plays silence. The I2S writes block on the codec, so that is its
// real rate. Measured from one block to another, not from the clock, so the
// 512-frame blocks do not round it.
uint32_t tpk_audio_ring_measure_rate(void) {
    vTaskDelay(pdMS_TO_TICKS(200));  // the DMA buffers fill first
    uint32_t c0, c1;
    int64_t  t0, t1;
    consumed_now(&c0, &t0);
    vTaskDelay(pdMS_TO_TICKS(1000));
    consumed_now(&c1, &t1);
    const uint32_t rate = t1 > t0 ? (uint32_t)((uint64_t)(c1 - c0) * 1000000 / (uint64_t)(t1 - t0)) : 0;
    if (rate > TPK_AUDIO_SAMPLE_RATE * 3 / 4 && rate < TPK_AUDIO_SAMPLE_RATE * 5 / 4) {
        out_rate = rate;
    }
    ESP_LOGI(TAG, "Codec asked for %d Hz, measured %u Hz, mixing at %u Hz", TPK_AUDIO_SAMPLE_RATE, (unsigned)rate,
             (unsigned)out_rate);
    return out_rate;
}

uint32_t tpk_audio_ring_rate(void) {
    return out_rate;
}

uint32_t tpk_audio_ring_level(void) {
    return ring_fill();
}

bool tpk_audio_ring_low(void) {
    return ring_fill() < RING_LOW;
}

void tpk_audio_ring_stats(uint32_t* out_underruns, uint32_t* out_consumed) {
    uint32_t frames;
    int64_t  us;
    consumed_now(&frames, &us);
    if (out_underruns != NULL) {
        *out_underruns = underruns;
    }
    if (out_consumed != NULL) {
        *out_consumed = frames;
    }
}
