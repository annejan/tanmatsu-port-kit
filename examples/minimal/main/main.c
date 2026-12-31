// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: CC0-1.0
//
// tanmatsu-port-kit example: every component in one small app.
//
// - The crash record first, then the SD log, the build stamp and the report
//   of a previous crash or stall. A run after a crash only reports it and
//   goes to the launcher. The report is in /sd/tpk-minimal/crash.txt too,
//   the only one that a release build leaves.
// - The steps of the start have names and a limit of 20 s each (tpk_start.h).
//   "hang" in autorun.txt stops in one of them.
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
//   report and goes to the launcher. F2 stalls on purpose: the stall detector
//   restarts the badge after 30 s, and the next start does the same.
// - F3 changes the size of the picture: 320x240, 160x120 and 320x200, each
//   scaled to fit the panel by itself (tpk_display_present_async_sized()).
// - A test with nobody at the badge: one word in /sd/tpk-minimal/autorun.txt
//   ("sizes", "crash", "fault", "stack", "foreign", "logstop" or "stall") does the same 2 s after the
//   start. The file is removed when it is read.
// - The heartbeat line every 5 s, with the stack the main task has left.
//   "record" in autorun.txt also writes it to /sd/tpk-minimal/record.txt
//   every 2 s for 9 s: the test record for a release build, which has no
//   log. "shot" writes the picture on the panel to /sd/tpk-minimal/shot.raw
//   (tools/shot2png.py makes a PNG of it).
// - "faults" in autorun.txt does what went wrong once in the kit: a long line
//   in the log and in the record, a profile of a task that ends, and a file
//   buffer that is exactly full.
// - "raster" in autorun.txt compares the rasteriser's vector code with C and
//   draws a room for 4 s, on this core alone and with the other one.
//
// This file is CC0-1.0, to copy into a port. The kit's components are MIT
// and BSD-2-Clause: the app links no GPL code.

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
#include "bsp/tanmatsu.h"
#include "esp_app_desc.h"
#include "esp_heap_caps.h"
#include "esp_attr.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/idf_additions.h"
#include "freertos/task.h"
#include "nvs_flash.h"
#include "tpk_audio.h"
#include "tpk_audio_ring.h"
#include "tpk_crashlog.h"
#include "tpk_display.h"
#include "tpk_heartbeat.h"
#include "tpk_profiler.h"
#include "tpk_raster.h"
#include "tpk_sdlog.h"
#include "tpk_start.h"

static char const TAG[] = "minimal";

#define SD_ROOT  "/sd"
#define DATA_DIR SD_ROOT "/tpk-minimal"  // the user sees /tpk-minimal on the card
#define PIC_W    320
#define PIC_H    240
#define FPS      60

// The picture's sizes for F3. All are drawn in the top left corner of a
// 320x240 picture, so the lines stay PIC_W pixels apart.
static const struct {
    int w, h;
} sizes[] = {{PIC_W, PIC_H}, {160, 120}, {320, 200}};
#define SIZES ((int)(sizeof(sizes) / sizeof(sizes[0])))

// The BSP owns the SD card. A card that was busy in the launcher a moment ago
// can need a second try.
static esp_err_t mount_sd_card(void) {
    esp_err_t err = ESP_FAIL;
    for (int attempt = 0; attempt < 3; attempt++) {
        tpk_start_step("card");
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
static void draw_picture(uint16_t* pic, unsigned frame, int w, int h) {
    static const uint16_t bars[8] = {0xFFFF, 0xFFE0, 0x07FF, 0x07E0, 0xF81F, 0xF800, 0x001F, 0x0000};
    for (int y = 0; y < h; y++) {
        uint16_t* row = pic + y * PIC_W;
        for (int x = 0; x < w; x++) {
            if (y < h * 2 / 3) {
                row[x] = bars[x * 8 / w];
            } else {
                const unsigned v = (unsigned)x * 255 / (unsigned)(w - 1);
                row[x]           = rgb565(v, v, v);
            }
        }
    }
    const int bar = (int)(frame % (unsigned)w);
    for (int y = 0; y < h; y++) {
        for (int x = bar; x < bar + 4 && x < w; x++) {
            pic[y * PIC_W + x] = 0xFFFF;
        }
    }
}

// What autorun.txt asks for, and what F1 and F2 do.
static void crash_on_purpose(bool fault_in_the_record) {
    ESP_LOGW(TAG, "Crashing on purpose%s", fault_in_the_record ? ", with a second fault while the record is written" : "");
    tpk_sdlog_flush();
    if (fault_in_the_record) {
        tpk_crashlog_test_wrapper_fault();
    }
    *(volatile int*)0 = 0;
}

// More on the stack than the task has, as an engine's large local arrays do.
// The stack is in PSRAM, as a game's is.
static __attribute__((noinline)) void deep_task(void* arg) {
    volatile char large[24 * 1024];
    large[0] = (char)(uintptr_t)arg;
    ESP_LOGE(TAG, "The stack guard did not stop this (%d)", large[0]);
    vTaskDelete(NULL);
}

static void overflow_on_purpose(void) {
    ESP_LOGW(TAG, "Overflowing a stack on purpose");
    tpk_sdlog_flush();
    xTaskCreatePinnedToCoreWithCaps(deep_task, "deep", 16 * 1024, NULL, 5, NULL, 0, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    vTaskDelay(pdMS_TO_TICKS(1000));
}

// ---- "faults": what went wrong once, each with a line that says how it goes now ----
static void short_task(void* arg) {
    (void)arg;
    vTaskDelay(pdMS_TO_TICKS(200));
    vTaskDelete(NULL);
}

// The speaker's amplifier, read back from the coprocessor: 1 on, 0 off, -1 not read
static int amplifier_state(void) {
    tanmatsu_coprocessor_handle_t coprocessor = NULL;
    bool                          on          = false;
    if (bsp_tanmatsu_coprocessor_get_handle(&coprocessor) != ESP_OK ||
        tanmatsu_coprocessor_get_amplifier_enable(coprocessor, &on) != ESP_OK) {
        return -1;
    }
    return on;
}

static void faults_test(void) {
    static char text[401];
    memset(text, 'x', sizeof(text) - 1);
    tpk_heartbeat_record(DATA_DIR "/record.txt");

    // Longer than the log's buffer on the stack: whole, and the next line stands alone
    ESP_LOGI(TAG, "FAULTS a line of 400: %s|END", text);
    ESP_LOGI(TAG, "FAULTS the next line");
    tpk_heartbeat_note("FAULTS a note of 400: %s|END", text);

    // The task ends after 200 ms and its memory gets other contents
    // while the sampler still runs
    tpk_profiler_stop(DATA_DIR "/profile.bin");
    TaskHandle_t task = NULL;
    if (xTaskCreatePinnedToCore(short_task, "short", 3072, NULL, 5, &task, xPortGetCoreID()) == pdPASS) {
        tpk_profiler_start(task, xPortGetCoreID());
        vTaskDelay(pdMS_TO_TICKS(400));
        static void* blocks[64];
        for (int i = 0; i < 64; i++) {
            const size_t size = i % 8 == 0 ? 3072 : 128 + (size_t)(i % 8) * 64;
            blocks[i]         = heap_caps_malloc(size, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
            if (blocks[i] != NULL) {
                memset(blocks[i], 0xA5, size);
            }
        }
        vTaskDelay(pdMS_TO_TICKS(400));
        for (int i = 0; i < 64; i++) {
            heap_caps_free(blocks[i]);
        }
        tpk_profiler_stop(DATA_DIR "/ended.bin");
        ESP_LOGI(TAG, "FAULTS the profile of a task that ended: passed");
        tpk_heartbeat_note("FAULTS the profile of a task that ended: passed");
    }

    // A buffer that small writes fill to the last byte, then one byte more
    static char buffer[128 + 1];
    buffer[128] = 0x55;
    FILE* f     = fopen(DATA_DIR "/faults.txt", "wb");
    bool  kept  = false;
    if (f != NULL && setvbuf(f, buffer, _IOFBF, 128) == 0) {
        for (int i = 0; i < 4; i++) {
            fwrite(text, 1, 32, f);
        }
        fputc('y', f);
        kept = buffer[128] == 0x55;
    }
    if (f != NULL) {
        fclose(f);
    }
    ESP_LOGI(TAG, "FAULTS the byte behind a full file buffer: %s", kept ? "passed" : "FAILED");
    tpk_heartbeat_note("FAULTS the byte behind a full file buffer: %s", kept ? "passed" : "FAILED");

    // The sound starts again at volume 0, then gets its volume back
    const int percent = tpk_audio_get_volume() > 0 ? tpk_audio_get_volume() : 20;  // (0 in the launcher)
    tpk_audio_stop();
    tpk_audio_set_volume(0);
    const esp_err_t started = tpk_audio_ring_start();
    const int       at_0    = amplifier_state();
    tpk_audio_set_volume(percent);
    const int   after = amplifier_state();
    const char* sound = started == ESP_OK && at_0 == 0 && after == 1 ? "passed" : "FAILED";
    ESP_LOGI(TAG, "FAULTS the amplifier: %d at volume 0, %d at %d: %s", at_0, after, percent, sound);
    tpk_heartbeat_note("FAULTS the amplifier: %d at volume 0, %d at %d: %s", at_0, after, percent, sound);
}

// Waits in a function that runs from RAM, as code copied to PSRAM does: its
// return address is in the stall record only because its range is named.
static IRAM_ATTR __attribute__((noinline)) void stall_in_ram(void) {
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(1000));  // no tpk_crashlog_progress()
    }
}

static void stall_on_purpose(void) {
    ESP_LOGW(TAG, "Stalling on purpose in RAM code at %p: the stall detector restarts the badge", stall_in_ram);
    tpk_crashlog_code_range((const char*)stall_in_ram, (const char*)stall_in_ram + 64);
    tpk_sdlog_flush();
    stall_in_ram();
}

// Stops and starts the log while a task on the other core logs and asks for a
// sync without a pause: a line that comes while the log stops must do no harm.
static volatile bool noise_on = false;
static volatile bool noise_gone = false;
static void          noise_task(void* arg) {
    (void)arg;
    unsigned n = 0;
    while (noise_on) {
        tpk_sdlog_printf("noise %u\n", n++);
        tpk_sdlog_sync();
        if ((n & 15) == 0) {
            vTaskDelay(1);
        }
    }
    noise_gone = true;
    vTaskDelete(NULL);
}

static void stop_the_log_under_load(void) {
    const int rounds = 200;
    noise_on         = true;
    // On the core the writer is not on: the two must run at the same time.
    xTaskCreatePinnedToCore(noise_task, "noise", 4096, NULL, 5, NULL, 1 - CONFIG_TPK_SDLOG_TASK_CORE);
    int64_t shortest = INT64_MAX, longest = 0;
    int     slow     = 0;
    for (int i = 0; i < rounds; i++) {
        const int64_t a = esp_timer_get_time();
        tpk_sdlog_stop();
        const int64_t d = esp_timer_get_time() - a;
        shortest        = d < shortest ? d : shortest;
        longest         = d > longest ? d : longest;
        slow           += d > 1000000;
        tpk_sdlog_start(DATA_DIR "/logstop.txt", NULL);
        vTaskDelay(pdMS_TO_TICKS(5));
        tpk_crashlog_progress();
    }
    noise_on = false;
    while (!noise_gone) {
        vTaskDelay(1);
    }
    ESP_LOGW(TAG, "LOGSTOP %d rounds done, a stop took %d to %d ms, %d above 1 s, %u bytes of heap free", rounds,
             (int)(shortest / 1000), (int)(longest / 1000), slow, (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL));
    tpk_sdlog_flush();
}

// ---- "raster": a room with textures of 256 x 256, and a light that is added ----
static struct {
    tpk_raster_list_t list;
    tpk_raster_band_t band[2];
    int*              next;
    uint16_t*         picture;
    TaskHandle_t      other, caller;
} raster;

static void raster_other_core(void* arg) {
    (void)arg;
    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        tpk_raster_draw(&raster.list, &raster.band[1], raster.next, raster.picture);
        xTaskNotifyGive(raster.caller);
    }
}

// One wall of the room: its corners are around the eye, which is at (0, 0, 0). Cuts at the near plane, then projects.
static void raster_wall(const float at[4][3], const tpk_raster_face_t* face, float light) {
    static const float  uv[4][2] = {{0, 0}, {2, 0}, {2, 2}, {0, 2}};
    tpk_raster_corner_t cut[8];
    int                 n = 0;
    for (int i = 0; i < 4; i++) {
        const int   o  = (i + 1) & 3;
        const float za = at[i][2], zb = at[o][2], near = 0.6f;
        if (za >= near) {
            cut[n++] = (tpk_raster_corner_t){at[i][0], at[i][1], za, uv[i][0], uv[i][1], 0, 0, light, light, light};
        }
        if ((za >= near) != (zb >= near)) {
            const float t = (near - za) / (zb - za);
            cut[n++]      = (tpk_raster_corner_t){at[i][0] + (at[o][0] - at[i][0]) * t,
                                                  at[i][1] + (at[o][1] - at[i][1]) * t,
                                                  near,
                                                  uv[i][0] + (uv[o][0] - uv[i][0]) * t,
                                                  uv[i][1] + (uv[o][1] - uv[i][1]) * t,
                                                  0,
                                                  0,
                                                  light,
                                                  light,
                                                  light};
        }
    }
    for (int i = 0; i < n; i++) {
        cut[i].q = 1.0f / cut[i].q;
        cut[i].x = PIC_W / 2 + cut[i].x * cut[i].q * (PIC_W / 2);
        cut[i].y = PIC_H / 2 - cut[i].y * cut[i].q * (PIC_W / 2);
    }
    if (n >= 3) {
        tpk_raster_add(&raster.list, cut, n, face);
    }
}

static void raster_test(uint16_t* const* pictures) {
    const tpk_raster_config_t config  = TPK_RASTER_CONFIG_DEFAULT();
    const unsigned            differ  = tpk_raster_test(pictures[0]);
    uint16_t*                 texture = heap_caps_malloc(256 * 256 * 2, MALLOC_CAP_SPIRAM);
    void*                     lists   = heap_caps_aligned_alloc(64, tpk_raster_list_bytes(&config), MALLOC_CAP_SPIRAM);
    raster.next                       = heap_caps_malloc(sizeof(int), MALLOC_CAP_INTERNAL);
    raster.caller                     = xTaskGetCurrentTaskHandle();
    bool ok = texture != NULL && lists != NULL && raster.next != NULL;
    for (int i = 0; i < 2 && ok; i++) {
        void* band = heap_caps_aligned_alloc(64, tpk_raster_band_bytes(&config), MALLOC_CAP_INTERNAL);
        ok         = band != NULL;
        if (ok) {
            tpk_raster_band_init(&raster.band[i], &config, band);
        }
    }
    if (!ok || xTaskCreatePinnedToCore(raster_other_core, "raster", 4096, NULL, 5, &raster.other, 1 - xPortGetCoreID()) != pdPASS) {
        ESP_LOGE(TAG, "No memory for the rasteriser");
        return;
    }
    tpk_raster_list_init(&raster.list, &config, lists);
    for (int y = 0; y < 256; y++) {  // stones of 32 texels with a line of mortar, and a shade that shows each quarter
        for (int x = 0; x < 256; x++) {
            const int  row    = y / 32;
            const bool mortar = y % 32 < 2 || (x + row % 2 * 16) % 32 < 2;
            const int  c      = mortar ? 8 : 16 + (x * 7 + y * 13) % 5 + (x > 127) * 6;
            texture[y * 256 + x] = (uint16_t)(0x8000 | c << 10 | (c - (y > 127) * 6) << 5 | c * 2 / 3);
        }
    }
    int64_t us[2] = {0, 0};
    for (int frame = 0; frame < 240; frame++) {
        const bool        both = frame >= 120;
        const float       a = (float)frame * 0.05f, s = sinf(a), c = cosf(a);
        tpk_raster_face_t stone = {.texture = texture, .width = 256, .height = 256, .levels = 1, .alpha = 1, .depth = true};
        tpk_raster_face_t glow  = {.levels = 1, .alpha = 1, .depth = true, .add = true};
        uint16_t*         pic   = pictures[frame % 3];
        while (tpk_display_picture_busy(pic)) {
            vTaskDelay(1);
        }
        tpk_raster_list_begin(&raster.list, PIC_W, PIC_H);
        for (int side = 0; side < 6; side++) {
            static const float corner[4][2] = {{-1, 1}, {1, 1}, {1, -1}, {-1, -1}};
            float              at[4][3];
            for (int i = 0; i < 4; i++) {
                const float p = corner[i][0] * 4, q = corner[i][1] * 4;
                // four walls, the floor and the ceiling, turned around the eye
                const float x = side < 4 ? (side == 0 ? p : side == 1 ? 4 : side == 2 ? -p : -4) : p;
                const float z = side < 4 ? (side == 0 ? 4 : side == 1 ? -p : side == 2 ? -4 : p) : (side == 4 ? -q : q);
                const float y = side < 4 ? q : side == 4 ? -4 : 4;
                at[i][0] = x * c - z * s, at[i][1] = y, at[i][2] = x * s + z * c;
            }
            raster_wall(at, &stone, side < 4 ? 1.0f : 0.6f);
        }
        const float light[4][3] = {{-1, 1, 2.5f}, {1, 1, 2.5f}, {1, -1, 2.5f}, {-1, -1, 2.5f}};
        raster_wall(light, &glow, 0.25f);
        raster.picture      = pic;
        *raster.next        = 0;
        const int64_t start = esp_timer_get_time();
        if (both) {
            xTaskNotifyGive(raster.other);
        }
        tpk_raster_draw(&raster.list, &raster.band[0], raster.next, pic);
        if (both) {
            ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        }
        us[both] += esp_timer_get_time() - start;
        tpk_display_present_async(pic);
        tpk_heartbeat_frame();
        tpk_crashlog_progress();
    }
    ESP_LOGI(TAG, "RASTER rows that differ from C: %u; a picture of %dx%d: %d us on one core, %d us on two", differ, PIC_W, PIC_H,
             (int)(us[0] / 120), (int)(us[1] / 120));
    tpk_heartbeat_note("raster: %u rows differ, %d us, %d us on two cores", differ, (int)(us[0] / 120), (int)(us[1] / 120));
    ESP_LOGI(TAG, "RASTER picture: %s", esp_err_to_name(tpk_display_dump(DATA_DIR "/raster.raw", false)));
}

// The example's own part of the heartbeat line: what the panel and the sound
// ring did since the line before.
static void beat_extra(char* text, size_t size) {
    static uint32_t last_shown;
    static int64_t  last_us;
    const int64_t   now = esp_timer_get_time();
    tpk_display_stats_t shown;
    tpk_display_get_stats(&shown);
    uint32_t underruns, consumed;
    tpk_audio_ring_stats(&underruns, &consumed);
    const float secs = last_us != 0 ? (now - last_us) / 1e6f : 0.0f;
    snprintf(text, size, "%.1f shown, %lu replaced, %lu flips without signal; ring %lu, %lu underruns",
             secs > 0.0f ? (shown.presented - last_shown) / secs : 0.0f, (unsigned long)shown.replaced,
             (unsigned long)shown.signal_timeouts, (unsigned long)tpk_audio_ring_level(), (unsigned long)underruns);
    last_shown = shown.presented;
    last_us    = now;
}

// One word from the trigger file, which is removed: a test that starts again
// after a crash must not run twice.
static void read_autorun(char* word, size_t size) {
    word[0] = '\0';
    FILE* f = fopen(DATA_DIR "/autorun.txt", "r");
    if (f == NULL) {
        return;
    }
    char format[16];
    snprintf(format, sizeof(format), "%%%us", (unsigned)(size - 1));
    if (fscanf(f, format, word) != 1) {
        word[0] = '\0';
    }
    fclose(f);
    remove(DATA_DIR "/autorun.txt");
}

// Leave to the launcher in the order the SNES port worked out: nothing is
// left running that could keep the badge on a light-blue screen.
static void leave(void) {
    tpk_crashlog_pause(true);
    ESP_LOGI(TAG, "Leaving");
    tpk_heartbeat_quit();  // the record's last line, when there is a record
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
    const bool crashed = tpk_start_begin();  // or the last start hung
#if !CONFIG_TPK_CRASHLOG
    // Without the panic wrapper nothing clears the app slot after a crash:
    // go to the launcher instead of starting again.
    if (tpk_crashlog_previous_reset_crashed()) {
        bsp_device_restart_to_launcher();
    }
#endif

    tpk_start_step("settings");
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
    tpk_start_step("badge");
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

    tpk_start_step("report");
    // The build stamp changes at every link: sha256sum of the saved ELF files
    // finds the build that wrote this log.
    const esp_app_desc_t* app = esp_app_get_description();
    char                  elf[17];
    esp_app_get_elf_sha256(elf, sizeof(elf));
    ESP_LOGI(TAG, "Port kit example %s, ELF %s", app->version, elf);

    // A crash early in start-up must not take its own report with it. A
    // release build has no log: this file is all that it leaves.
    tpk_crashlog_report_file(DATA_DIR "/crash.txt");
    tpk_sdlog_flush();
    if (crashed) {
        // This run only reports the crash of the previous one: in the log,
        // and in the test record when a test left one.
        if (have_card) {
            tpk_heartbeat_note_crash(DATA_DIR "/record.txt");
        }
        tpk_sdlog_stop();
        bsp_device_restart_to_launcher();
        return;
    }
    tpk_crashlog_watch();
    char autorun[16] = "";
    if (have_card) {
        read_autorun(autorun, sizeof(autorun));
        if (autorun[0] != '\0') {
            ESP_LOGI(TAG, "AUTORUN %s", autorun);
        }
        tpk_profiler_start(xTaskGetCurrentTaskHandle(), xPortGetCoreID());
    }

    if (strcmp(autorun, "hang") == 0) {
        tpk_start_step("hang on purpose");
        for (;;) {
        }
    }

    // The heartbeat: frame rate, heap, and the stack this task has left. In
    // a build without a log it makes no line, unless a test asks for the
    // record on the card.
    tpk_heartbeat_watch_stack(xTaskGetCurrentTaskHandle());
    tpk_heartbeat_set_extra(beat_extra);
    tpk_heartbeat_start(5);
    if (strcmp(autorun, "record") == 0) {
        tpk_heartbeat_start(2);
        if (!tpk_heartbeat_record(DATA_DIR "/record.txt")) {
            ESP_LOGW(TAG, "No test record");
        }
    }

    // Picture
    tpk_start_step("picture");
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
    tpk_start_step("sound");
    const int volume = tpk_audio_launcher_volume();  // the example keeps no volume of its own
    tpk_audio_set_volume(volume);
    tpk_heartbeat_note("volume %d, as in the launcher", volume);
    if (tpk_audio_ring_start() != ESP_OK) {
        ESP_LOGE(TAG, "The sound did not start");
        leave();
    }
    const uint32_t rate = tpk_audio_ring_measure_rate();

    // USB
    tpk_start_step("usb");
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
    const int64_t  start_us   = esp_timer_get_time();
    bool           profiling  = have_card;
    int            size       = 0;  // index in sizes[]
    tpk_start_done();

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
                    crash_on_purpose(false);
                }
                if (event.args_navigation.key == BSP_INPUT_NAVIGATION_KEY_F2) {
                    stall_on_purpose();
                }
                if (event.args_navigation.key == BSP_INPUT_NAVIGATION_KEY_F3) {
                    size = (size + 1) % SIZES;
                    ESP_LOGI(TAG, "Pictures of %dx%d", sizes[size].w, sizes[size].h);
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

        // The trigger file's test, 2 s after the start
        const int64_t run_us = esp_timer_get_time() - start_us;
        if (autorun[0] != '\0' && run_us > 2000000) {
            if (strcmp(autorun, "crash") == 0) {
                crash_on_purpose(false);
            } else if (strcmp(autorun, "fault") == 0) {
                crash_on_purpose(true);
            } else if (strcmp(autorun, "stack") == 0) {
                overflow_on_purpose();
            } else if (strcmp(autorun, "faults") == 0) {
                faults_test();
                ESP_LOGI(TAG, "AUTORUN done");
                leave();
            } else if (strcmp(autorun, "foreign") == 0) {
                // The record is then another app's: the next start must
                // drop it and run on.
                tpk_crashlog_test_foreign_record();
                crash_on_purpose(false);
            } else if (strcmp(autorun, "logstop") == 0) {
                autorun[0] = '\0';
                stop_the_log_under_load();
            } else if (strcmp(autorun, "stall") == 0) {
                stall_on_purpose();
            } else if (strcmp(autorun, "shot") == 0) {
                // The picture that is on the panel, as this app drew it. The
                // result is in a variable first: a release build has no log.
                const esp_err_t dumped = tpk_display_dump(DATA_DIR "/shot.raw", false);
                ESP_LOGI(TAG, "AUTORUN shot: %s", esp_err_to_name(dumped));
                tpk_heartbeat_note("shot.raw: %s", esp_err_to_name(dumped));
                leave();
            } else if (strcmp(autorun, "raster") == 0) {
                raster_test(pictures);
                ESP_LOGI(TAG, "AUTORUN done");
                leave();
            } else if (strcmp(autorun, "record") == 0) {
                // The heartbeat writes the record; a line of the app's own
                // at 5 s, and the end at 9 s.
                static bool noted;
                if (!noted && run_us > 5000000) {
                    noted = true;
                    tpk_heartbeat_note("frame %u", frame);
                }
                if (run_us > 9000000) {
                    ESP_LOGI(TAG, "AUTORUN done");
                    leave();
                }
            } else if (strcmp(autorun, "sizes") == 0) {
                // Each size for 2 s, the first one once more, then leave
                const int step = (int)((run_us - 2000000) / 2000000);
                if (step > SIZES) {
                    ESP_LOGI(TAG, "AUTORUN done");
                    leave();
                }
                if (size != (step + 1) % SIZES) {
                    size = (step + 1) % SIZES;
                    ESP_LOGI(TAG, "Pictures of %dx%d", sizes[size].w, sizes[size].h);
                }
            } else {
                ESP_LOGW(TAG, "AUTORUN: no test of that name");
                autorun[0] = '\0';
            }
        }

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
            draw_picture(pic, frame, sizes[size].w, sizes[size].h);
            if (size == 0) {
                tpk_display_present_async(pic);  // the size of tpk_display_init()
            } else {
                tpk_display_present_async_sized(pic, (size_t)sizes[size].w, (size_t)sizes[size].h, PIC_W);
            }
        }
        frame++;
        tpk_heartbeat_frame();

        const int64_t now = esp_timer_get_time();
        if (profiling && now - start_us > 5000000) {
            profiling = false;
            tpk_profiler_stop(DATA_DIR "/profile.bin");
        }
    }
}
