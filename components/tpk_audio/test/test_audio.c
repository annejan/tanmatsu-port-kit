// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: BSD-2-Clause
//
// tpk_audio on a PC: when the speaker's amplifier is on (test/run.sh).

#include <stdio.h>

#include "../src/tpk_audio.c"

static bool  amplifier;
static int   switches;  // calls that set the amplifier
static float codec_volume;
static bool  channel_on = true;
static int   failures;

esp_err_t bsp_audio_get_i2s_handle(i2s_chan_handle_t* out_handle) {
    *out_handle = &channel_on;
    return ESP_OK;
}
esp_err_t bsp_audio_set_rate(uint32_t rate) {
    (void)rate;
    return ESP_OK;
}
esp_err_t bsp_audio_set_volume(float percentage) {
    codec_volume = percentage;
    return ESP_OK;
}
esp_err_t bsp_audio_set_amplifier(bool enable) {
    amplifier = enable;
    switches++;
    return ESP_OK;
}
esp_err_t i2s_channel_enable(i2s_chan_handle_t handle) {
    (void)handle;
    channel_on = true;
    return ESP_OK;
}
esp_err_t i2s_channel_disable(i2s_chan_handle_t handle) {
    (void)handle;
    channel_on = false;
    return ESP_OK;
}
// The first write after the channel went off fails, the next one ends the task
esp_err_t i2s_channel_write(i2s_chan_handle_t handle, const void* data, size_t size, size_t* written, uint32_t ms) {
    (void)handle, (void)data, (void)ms;
    if (!channel_on) {
        *written = 0;
        return ESP_ERR_INVALID_STATE;
    }
    *written = size;
    running  = false;
    return ESP_OK;
}
void vTaskDelay(TickType_t ticks) {
    (void)ticks;
}

static void fill(int16_t* samples, int frames) {
    memset(samples, 0, (size_t)frames * 4);
}

static void check(bool good, const char* what) {
    if (!good) {
        printf("tpk_audio: %s: FAILED\n", what);
        failures++;
    }
}

// The task finds the channel off and brings it back
static void lose_the_channel(void) {
    channel_on = false;
    running    = true;
    audio_task_entry(NULL);
}

static void stop(void) {
    audio_task = NULL;  // the stub's task does not end by itself
    tpk_audio_stop();
}

int main(void) {
    // An app that never sets a volume, and one that sets it before the start
    check(tpk_audio_start(fill) == ESP_OK && amplifier && codec_volume == 100, "on after a start");
    stop();
    check(!amplifier, "off after the stop");
    tpk_audio_set_volume(40);
    check(!amplifier, "a volume without a start switches nothing on");
    tpk_audio_start(fill);
    check(amplifier && codec_volume == 40, "on after a start at 40");

    // An app that has it off for headphones: the volume keys leave it alone
    bsp_audio_set_amplifier(false);
    tpk_audio_set_volume(0);
    tpk_audio_set_volume(45);
    check(!amplifier, "the app's own switch stays");
    stop();

    // A start in silence, with the amplifier still on from before
    tpk_audio_set_volume(0);
    amplifier = true;
    tpk_audio_start(fill);
    check(!amplifier && codec_volume == 0, "off after a start at 0");
    lose_the_channel();
    check(channel_on && !amplifier, "off at 0 after the channel came back");
    tpk_audio_set_volume(0);
    check(!amplifier, "off while the volume stays 0");
    tpk_audio_set_volume(5);
    check(amplifier && codec_volume == 5, "on with the first volume above 0");
    const int before = switches;
    tpk_audio_set_volume(10);
    check(switches == before, "switched once only");
    bsp_audio_set_amplifier(false);
    lose_the_channel();
    check(amplifier, "on after the channel came back");
    stop();

    // The volume of a start in silence comes after the stop
    tpk_audio_set_volume(0);
    tpk_audio_start(fill);
    stop();
    tpk_audio_set_volume(50);
    check(!amplifier, "off after a stop, whatever the volume");

    if (failures == 0) {
        puts("tpk_audio: passed");
    }
    return failures != 0;
}
