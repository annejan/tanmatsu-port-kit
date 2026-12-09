// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: CC0-1.0
//
// tanmatsu-port-kit example: every component in one small app.
//
// - The crash record first, then the SD log, the build stamp and the report
//   of a previous crash or stall. A run after a crash only reports it and
//   goes to the launcher.
// - A 320x240 test picture, scaled and rotated by the PPA, presented through
//   the mailbox from three pictures.
// - A 440 Hz tone for one second through the sound ring, at the codec's
//   measured rate. The ring's high mark paces the loop.
// - USB mice and pads through badge_hid: presses are logged.
// - The tick profiler for the first 5 s, written to the card.
// - Esc or the power button leaves the way every port should: pause the
//   stall detector, stop the sound, wait for the last picture (at most
//   500 ms), stop USB, flush the log, then the launcher.
// - F1 crashes on purpose, to test the crash path: the next start logs the
//   report and goes to the launcher.
//
// This file is CC0-1.0, to copy into a port. The app as a whole links GPL
// components (tpk_audio_ring, tpk_crashlog, tpk_profiler) and is
// GPL-3.0-or-later.

#include <math.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#include "badge_hid_host.h"
#include "bsp/device.h"
#include "bsp/display.h"
#include "bsp/input.h"
#include "bsp/power.h"
#include "bsp/storage.h"
#include "esp_app_desc.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs_flash.h"
#include "tpk_audio.h"
#include "tpk_audio_ring.h"
#include "tpk_crashlog.h"
#include "tpk_display.h"
#include "tpk_profiler.h"
#include "tpk_sdlog.h"

static char const TAG[] = "minimal";

#define SD_ROOT  "/sd"
#define DATA_DIR SD_ROOT "/tpk-minimal"  // the user sees /tpk-minimal on the card
#define PIC_W    320
#define PIC_H    240
#define FPS      60

// The BSP owns the SD card. A card that was busy in the launcher a moment ago
// can need a second try.
static esp_err_t mount_sd_card(void) {
    esp_err_t err = ESP_FAIL;
    for (int attempt = 0; attempt < 3; attempt++) {
        err = bsp_storage_mount(BSP_STORAGE_TYPE_SDCARD, SD_ROOT);
        if (err == ESP_OK) {
            return ESP_OK;
        }
        ESP_LOGW(TAG, "SD mount attempt %d failed: %s", attempt + 1, esp_err_to_name(err));
        vTaskDelay(pdMS_TO_TICKS(300));
    }
    return err;
}

static uint16_t rgb565(unsigned r, unsigned g, unsigned b) {
    return (uint16_t)(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
}

// Colour bars, a grey ramp, and a white bar that moves one pixel a frame, so
// a dropped or a torn picture shows.
static void draw_picture(uint16_t* pic, unsigned frame) {
    static const uint16_t bars[8] = {0xFFFF, 0xFFE0, 0x07FF, 0x07E0, 0xF81F, 0xF800, 0x001F, 0x0000};
    for (int y = 0; y < PIC_H; y++) {
        uint16_t* row = pic + y * PIC_W;
        for (int x = 0; x < PIC_W; x++) {
            if (y < PIC_H * 2 / 3) {
                row[x] = bars[x * 8 / PIC_W];
            } else {
                const unsigned v = (unsigned)x * 255 / (PIC_W - 1);
                row[x]           = rgb565(v, v, v);
            }
        }
    }
    const int bar = (int)(frame % PIC_W);
    for (int y = 0; y < PIC_H; y++) {
        for (int x = bar; x < bar + 4 && x < PIC_W; x++) {
            pic[y * PIC_W + x] = 0xFFFF;
        }
    }
}

// Leave to the launcher in the order the SNES port worked out: nothing is
// left running that could keep the badge on a light-blue screen.
static void leave(void) {
    tpk_crashlog_pause(true);
    ESP_LOGI(TAG, "Leaving");
    tpk_sdlog_flush();
    tpk_audio_stop();
    if (!tpk_display_present_wait_ms(500)) {
        ESP_LOGW(TAG, "The last picture did not finish in 500 ms");
    }
    // With a device in, badge_hid_deinit() refuses and the power stays on: the
    // restart takes it down.
    if (badge_hid_deinit() == ESP_OK) {
        bsp_power_set_usb_host_boost_enabled(false);
    }
    ESP_LOGI(TAG, "To the launcher");
    tpk_sdlog_flush();
    tpk_sdlog_stop();
    bsp_device_restart_to_launcher();
}

void app_main(void) {
    const bool crashed = tpk_crashlog_pending();
#if !CONFIG_TPK_CRASHLOG
    // Without the panic wrapper nothing clears the app slot after a crash:
    // go to the launcher instead of starting again.
    if (tpk_crashlog_previous_reset_crashed()) {
        bsp_device_restart_to_launcher();
    }
#endif

    esp_err_t res = nvs_flash_init();
    if (res == ESP_ERR_NVS_NO_FREE_PAGES || res == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        nvs_flash_erase();
        nvs_flash_init();
    }

    const bsp_configuration_t bsp_configuration = {
        .display =
            {
                .requested_color_format = BSP_DISPLAY_COLOR_FORMAT_16_565RGB,
                .num_fbs                = 2,  // the PPA draws into one while the other is on screen
            },
    };
    res = bsp_device_initialize(&bsp_configuration);
    if (res != ESP_OK) {
        ESP_LOGE(TAG, "Failed to initialize the BSP: %s", esp_err_to_name(res));
        return;
    }

    const bool have_card = mount_sd_card() == ESP_OK;
    if (have_card) {
        mkdir(DATA_DIR, 0777);
        tpk_sdlog_start(DATA_DIR "/log.txt", DATA_DIR "/log.old.txt");
    }
    // Every gamepad report otherwise logs a line, about 45 a second.
    esp_log_level_set("BADGE_HID_HOST", ESP_LOG_WARN);

    // The build stamp changes at every link: sha256sum of the saved ELF files
    // finds the build that wrote this log.
    const esp_app_desc_t* app = esp_app_get_description();
    char                  elf[17];
    esp_app_get_elf_sha256(elf, sizeof(elf));
    ESP_LOGI(TAG, "Port kit example %s, ELF %s", app->version, elf);

    // A crash early in start-up must not take its own report with it.
    tpk_crashlog_report();
    tpk_crashlog_report_stall();
    tpk_sdlog_flush();
    if (crashed) {
        // This run only reports the crash of the previous one.
        tpk_sdlog_stop();
        bsp_device_restart_to_launcher();
        return;
    }
    tpk_crashlog_watch();
    if (have_card) {
        tpk_profiler_start(xTaskGetCurrentTaskHandle(), xPortGetCoreID());
    }

    // Picture
    uint16_t* pictures[3];
    for (int i = 0; i < 3; i++) {
        pictures[i] = tpk_display_alloc_buffer(PIC_W, PIC_H);
        if (pictures[i] == NULL) {
            ESP_LOGE(TAG, "No memory for the pictures");
            leave();
        }
    }
    if (tpk_display_init(PIC_W, PIC_H) != ESP_OK) {
        ESP_LOGE(TAG, "The display did not start");
        leave();
    }

    // Sound: start before the first frame, measure, then mix at that rate.
    if (tpk_audio_ring_start() != ESP_OK) {
        ESP_LOGE(TAG, "The sound did not start");
        leave();
    }
    const uint32_t rate = tpk_audio_ring_measure_rate();

    // USB
    QueueHandle_t input = NULL;
    bsp_input_get_queue(&input);
    if (bsp_power_set_usb_host_boost_enabled(true) == ESP_OK && badge_hid_init(input) != ESP_OK) {
        ESP_LOGW(TAG, "No USB host");
        bsp_power_set_usb_host_boost_enabled(false);
    }
    tpk_sdlog_flush();

    static int16_t sound[2 * 1200];  // one frame of stereo at up to 72 kHz
    float          phase      = 0.0f;
    unsigned       frame      = 0;
    unsigned       made       = 0;  // frames since the last heartbeat
    unsigned       last_shown = 0;
    int64_t        beat_us    = esp_timer_get_time();
    const int64_t  start_us   = beat_us;
    bool           profiling  = have_card;

    for (;;) {
        // Events: the badge's keys, and what badge_hid posts for a USB keyboard
        bsp_input_event_t event;
        while (input != NULL && xQueueReceive(input, &event, 0) == pdTRUE) {
            if (event.type == INPUT_EVENT_TYPE_ACTION && event.args_action.type == BSP_INPUT_ACTION_TYPE_POWER_BUTTON &&
                event.args_action.state) {
                leave();
            }
            if (event.type == INPUT_EVENT_TYPE_NAVIGATION && event.args_navigation.state) {
                if (event.args_navigation.key == BSP_INPUT_NAVIGATION_KEY_ESC) {
                    leave();
                }
                if (event.args_navigation.key == BSP_INPUT_NAVIGATION_KEY_F1) {
                    ESP_LOGW(TAG, "F1: crashing on purpose");
                    tpk_sdlog_flush();
                    *(volatile int*)0 = 0;
                }
            }
        }
        badge_hid_state_t usb;
        badge_hid_take_state(&usb, true, true);
        if (usb.gamepad_pressed != 0 || usb.mouse_pressed != 0) {
            ESP_LOGI(TAG, "USB pressed: pad 0x%08lx (named 0x%08lx), mouse 0x%02x",
                     (unsigned long)usb.gamepad_pressed, (unsigned long)usb.gamepad.buttons.val,
                     (unsigned)usb.mouse_pressed);
        }
        tpk_crashlog_progress();  // from the event pump, not from the present call

        // One frame of sound: the tone for the first second, then silence.
        // The ring's high mark makes this wait, which paces the loop.
        const uint32_t frames = (rate + FPS / 2) / FPS;
        const bool     tone   = esp_timer_get_time() - start_us < 1000000;
        for (uint32_t i = 0; i < frames; i++) {
            const int16_t s  = tone ? (int16_t)(sinf(phase) * 6000.0f) : 0;
            sound[i * 2]     = s;
            sound[i * 2 + 1] = s;
            phase += 2.0f * (float)M_PI * 440.0f / (float)rate;
            if (phase > 2.0f * (float)M_PI) {
                phase -= 2.0f * (float)M_PI;
            }
        }
        tpk_audio_ring_write(sound, frames);

        // One picture: draw into one the mailbox does not hold
        uint16_t* pic = NULL;
        for (int i = 0; i < 3 && pic == NULL; i++) {
            uint16_t* candidate = pictures[(frame + i) % 3];
            if (!tpk_display_picture_busy(candidate)) {
                pic = candidate;
            }
        }
        if (pic != NULL && !tpk_audio_ring_low()) {
            draw_picture(pic, frame);
            tpk_display_present_async(pic);
        }
        frame++;
        made++;

        const int64_t now = esp_timer_get_time();
        if (profiling && now - start_us > 5000000) {
            profiling = false;
            tpk_profiler_stop(DATA_DIR "/profile.bin");
        }
        if (now - beat_us >= 5000000) {
            tpk_display_stats_t shown;
            tpk_display_get_stats(&shown);
            uint32_t underruns, consumed;
            tpk_audio_ring_stats(&underruns, &consumed);
            const float secs = (now - beat_us) / 1e6f;
            ESP_LOGI(TAG,
                     "%.1f frames/s made, %.1f shown, %lu replaced, %lu flips without signal; ring %lu, %lu "
                     "underruns; internal %u free, PSRAM %u free",
                     made / secs, (shown.presented - last_shown) / secs, (unsigned long)shown.replaced,
                     (unsigned long)shown.signal_timeouts, (unsigned long)tpk_audio_ring_level(),
                     (unsigned long)underruns, (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
                     (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
            last_shown = shown.presented;
            made       = 0;
            beat_us    = now;
        }
    }
}
