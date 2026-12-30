// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// Puts the game's picture on the Tanmatsu panel. From tanmatsu-lara
// (main/display.c), changed to scale by a fraction (from tanmatsu-redalert):
// not every game picture fits the 800x480 panel at a whole multiple.
//
// The panel is a 480x800 portrait DPI panel that the BSP reports with a default
// rotation of 270 degrees, so the landscape picture is turned a quarter turn in
// panel memory. The P4's Pixel Processing Accelerator (PPA) scales and rotates
// the RGB565 picture in one pass, straight into the panel driver's own
// framebuffers. With two of those, the PPA draws into the one not on screen
// and handing it back to the driver flips to it instead of copying it.
//
// The approach follows TIC-80's Tanmatsu port (src/system/tanmatsu/display.c,
// MIT licence), which worked out the no-copy path through esp_lcd_panel_dpi.c.
//
// tanmatsu-port-kit: tanmatsu-snes components/snes/port/display.c (8a0f99a:
// the input stride, the newest-picture-wins mailbox and the flip on the
// panel's refresh signal), with the non-square pixels of tanmatsu-duke3d
// components/duke3d/port/display.c (9bae467) and a wait with a time limit as
// in tanmatsu-supaplex (efae91c). Task and timing from Kconfig (TPK_DISPLAY_*).
// Later, here: the size goes through the mailbox with its picture, so a game
// can give each picture its own (tpk_display_present_async_sized(); the
// PonyCamp demo did this with a wrap of the PPA call, ponycamp-demo-2027
// main/ppa_overlay.c, 1fe6cdf), and the letterbox of a framebuffer is painted
// by the present task when the picture's area in it changes.

#include "tpk_display.h"
#include "tpk_panel_refresh.h"

#include "sdkconfig.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "bsp/display.h"
#include "driver/ppa.h"
#include "esp_cache.h"
#include "esp_heap_caps.h"
#include "esp_lcd_mipi_dsi.h"
#include "esp_log.h"
#include "esp_rom_sys.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

static char const TAG[] = "tpk_display";

// The PPA reads and writes through the cache, so its buffers must start and
// end on a line of the L2 cache. The line is 64 bytes by default and 128 with
// CONFIG_CACHE_L2_CACHE_LINE_128B; 128 is right for both. The PPA refused a
// 64-aligned picture in an app with the 128-byte line (tanmatsu-dosbox,
// build 4).
#define BUFFER_ALIGNMENT 128

static size_t panel_width  = 0;
static size_t panel_height = 0;

// Where a picture of one size lands on the panel.
typedef struct {
    size_t width, height;  // of the picture
    size_t stride;         // pixels from one line of the picture to the next
    float  scale;          // along the picture's width
    float  scale_tall;     // along the picture's height
    size_t blit_width, blit_height, offset_x, offset_y;  // the drawn area, in panel coordinates
} layout_t;

static layout_t current;              // of tpk_display_set_picture_size()
static float    pixel_aspect = 1.0f;  // height of a picture pixel over its width
static float    max_scale    = 0.0f;  // along the picture's width; 0: as large as fits

static tpk_display_overlay_fn overlay_fn  = NULL;
static void*                  overlay_ctx = NULL;

// How a picture pixel lands in panel memory, for the CPU fallback.
static bool transpose  = false;
static bool flip_outer = false;
static bool flip_inner = false;

static esp_lcd_panel_handle_t   panel_handle  = NULL;
static uint16_t*                panel_fb      = NULL;  // on screen
static uint16_t*                panel_fb_back = NULL;  // being drawn
static uint16_t*                scratch       = NULL;  // fallback when the driver's buffers are out of reach
// The picture area that each buffer has its letterbox painted for.
typedef struct {
    size_t x, y, width, height;
} area_t;
static area_t                   area_front, area_back, area_scratch;
static ppa_client_handle_t      ppa_client    = NULL;
static ppa_srm_rotation_angle_t ppa_rotation  = PPA_SRM_ROTATION_ANGLE_0;

// Handing a buffer to the driver only makes the DSI switch to it when the
// current refresh ends. Until then the old front buffer may still be scanned
// out, so it is not written again until the refresh on the new one has
// started (panel_refresh.c: the driver's on_refresh_done). Without that
// signal: until a full refresh (about 16.7 ms at 60 Hz) has passed since the
// flip. The signal took DevilutionX from 33 to 40 pictures a second and the
// Amiga port from 44 to 50.
#define FLIP_SETTLE_US CONFIG_TPK_DISPLAY_FLIP_SETTLE_US  // 16800
#define FLIP_SIGNAL_MS CONFIG_TPK_DISPLAY_FLIP_SIGNAL_MS  // 100: at most, then the fixed wait
static int64_t last_flip_us = 0;

static tpk_display_stats_t stats;

static size_t align_up(size_t value) {
    return (value + BUFFER_ALIGNMENT - 1) & ~(size_t)(BUFFER_ALIGNMENT - 1);
}

void tpk_display_set_pixel_aspect(float aspect) {
    pixel_aspect = aspect > 0.0f ? aspect : 1.0f;
}

void tpk_display_set_max_scale(float scale) {
    max_scale = scale > 0.0f ? scale : 0.0f;
}

uint16_t* tpk_display_alloc_buffer(size_t width, size_t height) {
    size_t bytes = align_up(width * height * sizeof(uint16_t));
    return heap_caps_aligned_calloc(BUFFER_ALIGNMENT, 1, bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
}

// Work out where a picture of this size lands. No side effects: the present
// task paints the letterbox when the area changes.
static esp_err_t fit(layout_t* l, size_t width, size_t height, size_t stride) {
    if (width == 0 || height == 0 || stride < width) {
        return ESP_ERR_INVALID_ARG;
    }
    if ((transpose ? height : width) > panel_width || (transpose ? width : height) > panel_height) {
        return ESP_ERR_NOT_SUPPORTED;
    }
    l->width  = width;
    l->height = height;
    l->stride = stride;

    // The panel's room along the picture's width and along its height
    float room_wide = (float)(transpose ? panel_height : panel_width);
    float room_tall = (float)(transpose ? panel_width : panel_height);
    float fit_wide  = room_wide / width;
    float fit_tall  = room_tall / (height * pixel_aspect);
    float scale     = fit_wide < fit_tall ? fit_wide : fit_tall;
    float scale_tall;
    if (max_scale > 0.0f && scale > max_scale) {
        scale = max_scale;
    }

    if (ppa_client != NULL) {
        // The PPA scales in steps of 1/16, and each direction by itself.
        // The small amount is for a product like 200 x 1.2, which is a
        // little more than 240 in a float: the picture must not get a
        // step smaller for that.
        scale      = floorf(scale * 16.0f + 0.01f) / 16.0f;
        scale_tall = floorf(scale * pixel_aspect * 16.0f + 0.01f) / 16.0f;
    } else {
        scale      = floorf(scale);  // the CPU path repeats whole pixels, as many in both directions
        scale_tall = scale;
    }
    if (scale < 1.0f) {
        scale = 1.0f;
    }
    if (scale_tall < 1.0f) {
        scale_tall = 1.0f;
    }
    l->scale      = scale;
    l->scale_tall = scale_tall;

    l->blit_width  = transpose ? (size_t)(height * scale_tall) : (size_t)(width * scale);
    l->blit_height = transpose ? (size_t)(width * scale) : (size_t)(height * scale_tall);
    if (l->blit_width > panel_width) {
        l->blit_width = panel_width;
    }
    if (l->blit_height > panel_height) {
        l->blit_height = panel_height;
    }
    l->offset_x = (panel_width - l->blit_width) / 2;
    l->offset_y = (panel_height - l->blit_height) / 2;
    return ESP_OK;
}

// Paint the letterbox of one buffer black, when its picture area is not the
// one of this layout. Only the letterbox: the picture area keeps what it
// shows (the loading screen) until a picture comes. True when it painted.
static bool letterbox(uint16_t* fb, area_t* area, const layout_t* l) {
    if (fb == NULL || (area->x == l->offset_x && area->y == l->offset_y && area->width == l->blit_width &&
                       area->height == l->blit_height)) {
        return false;
    }
    for (size_t y = 0; y < panel_height; y++) {
        uint16_t* row = fb + y * panel_width;
        if (y < l->offset_y || y >= l->offset_y + l->blit_height) {
            memset(row, 0, panel_width * sizeof(uint16_t));
        } else {
            memset(row, 0, l->offset_x * sizeof(uint16_t));
            memset(row + l->offset_x + l->blit_width, 0,
                   (panel_width - l->offset_x - l->blit_width) * sizeof(uint16_t));
        }
    }
    esp_cache_msync(fb, panel_width * panel_height * sizeof(uint16_t), ESP_CACHE_MSYNC_FLAG_DIR_C2M);
    *area = (area_t){l->offset_x, l->offset_y, l->blit_width, l->blit_height};
    return true;
}

esp_err_t tpk_display_init(size_t width, size_t height) {
    bsp_display_color_format_t color_format = 0;
    bsp_display_endianness_t   endianness   = BSP_DISPLAY_ENDIAN_LITTLE;

    esp_err_t res = bsp_display_get_parameters(&panel_width, &panel_height, &color_format, &endianness);
    if (res != ESP_OK) {
        ESP_LOGE(TAG, "Failed to read the display parameters: %s", esp_err_to_name(res));
        return res;
    }
    if (color_format != BSP_DISPLAY_COLOR_FORMAT_16_565RGB) {
        ESP_LOGE(TAG, "Unsupported display colour format %d, tpk_display needs RGB565", (int)color_format);
        return ESP_ERR_NOT_SUPPORTED;
    }
    if (endianness != BSP_DISPLAY_ENDIAN_LITTLE) {
        ESP_LOGW(TAG, "Panel is big-endian, colours will be wrong");
    }

    size_t panel_bytes = panel_width * panel_height * sizeof(uint16_t);

    // The driver refuses a call for more buffers than the BSP was told to make
    // (num_fbs), so with one buffer ask again for that one: a scratch buffer
    // of the same size would take back the memory that num_fbs = 1 saves.
    bool direct = false;
    if (bsp_display_get_panel(&panel_handle) == ESP_OK) {
        direct = esp_lcd_dpi_panel_get_frame_buffer(panel_handle, 2, (void**)&panel_fb, (void**)&panel_fb_back) == ESP_OK;
        if (!direct) {
            panel_fb_back = NULL;
            direct        = esp_lcd_dpi_panel_get_frame_buffer(panel_handle, 1, (void**)&panel_fb) == ESP_OK;
        }
    }
    // Nothing but us writes the driver's buffers, so the letterbox is painted
    // only when the picture size changes (tpk_display_set_picture_size).
    if (!direct || panel_fb == NULL) {
        ESP_LOGW(TAG, "No direct framebuffer access, drawing into a scratch buffer and blitting");
        panel_fb      = NULL;
        panel_fb_back = NULL;
        scratch       = heap_caps_aligned_calloc(BUFFER_ALIGNMENT, 1, panel_bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (scratch == NULL) {
            ESP_LOGE(TAG, "No memory for the scratch buffer");
            return ESP_ERR_NO_MEM;
        }
    }

    ppa_client_config_t ppa_config = {
        .oper_type             = PPA_OPERATION_SRM,
        .max_pending_trans_num = 1,
    };
    if (ppa_register_client(&ppa_config, &ppa_client) != ESP_OK) {
        ESP_LOGW(TAG, "No PPA client, rotating on the CPU instead");
        ppa_client = NULL;
    }

    ESP_LOGI(TAG, "Panel %ux%u, %s%s", (unsigned)panel_width, (unsigned)panel_height, ppa_client ? "PPA" : "CPU",
             panel_fb_back ? ", double buffered" : (panel_fb ? ", one buffer" : ""));
    res = tpk_display_set_picture_size(width, height);
    if (res == ESP_OK) {
        // No picture is on its way yet: black borders from the start, not
        // from the first picture.
        letterbox(panel_fb, &area_front, &current);
        letterbox(panel_fb_back, &area_back, &current);
        letterbox(scratch, &area_scratch, &current);
    }
    return res;
}

esp_err_t tpk_display_set_picture_stride(size_t stride) {
    if (stride < current.width) {
        return ESP_ERR_INVALID_ARG;
    }
    current.stride = stride;
    return ESP_OK;
}

esp_err_t tpk_display_set_picture_size(size_t width, size_t height) {
    switch (bsp_display_get_default_rotation()) {
        case BSP_DISPLAY_ROTATION_90:
            transpose    = true;
            flip_outer   = true;
            flip_inner   = false;
            ppa_rotation = PPA_SRM_ROTATION_ANGLE_90;
            break;
        case BSP_DISPLAY_ROTATION_180:
            transpose    = false;
            flip_outer   = true;
            flip_inner   = true;
            ppa_rotation = PPA_SRM_ROTATION_ANGLE_180;
            break;
        case BSP_DISPLAY_ROTATION_270:  // the Tanmatsu
            transpose    = true;
            flip_outer   = false;
            flip_inner   = true;
            ppa_rotation = PPA_SRM_ROTATION_ANGLE_270;
            break;
        case BSP_DISPLAY_ROTATION_0:
        default:
            transpose    = false;
            flip_outer   = false;
            flip_inner   = false;
            ppa_rotation = PPA_SRM_ROTATION_ANGLE_0;
            break;
    }

    layout_t        l;
    const esp_err_t res = fit(&l, width, height, width);
    if (res != ESP_OK) {
        ESP_LOGE(TAG, "Picture %ux%u does not fit the %ux%u panel", (unsigned)width, (unsigned)height,
                 (unsigned)panel_width, (unsigned)panel_height);
        return res;
    }
    // Pictures that wait for the panel keep the size they were offered with.
    current = l;
    ESP_LOGI(TAG, "Picture %ux%u at %.4fx by %.4fx as %ux%u at %u,%u", (unsigned)l.width, (unsigned)l.height,
             l.scale, l.scale_tall, (unsigned)l.blit_width, (unsigned)l.blit_height, (unsigned)l.offset_x,
             (unsigned)l.offset_y);
    return ESP_OK;
}

static void present_cpu(const uint16_t* picture, uint16_t* target, size_t stride, const layout_t* l) {
    // outer walks the picture axis that maps to panel rows, inner the one along a row
    const size_t outer_count = transpose ? l->width : l->height;
    const size_t inner_count = transpose ? l->height : l->width;
    const size_t s           = (size_t)l->scale;

    for (size_t outer = 0; outer < outer_count; outer++) {
        size_t    row_index = flip_outer ? (outer_count - 1 - outer) : outer;
        uint16_t* row       = target + (row_index * s) * stride;

        for (size_t inner = 0; inner < inner_count; inner++) {
            uint16_t  colour = transpose ? picture[inner * l->stride + outer] : picture[outer * l->stride + inner];
            size_t    column = flip_inner ? (inner_count - 1 - inner) : inner;
            uint16_t* out    = row + column * s;
            for (size_t i = 0; i < s; i++) {
                out[i] = colour;
            }
        }
        for (size_t i = 1; i < s; i++) {
            memcpy(row + i * stride, row, l->blit_width * sizeof(uint16_t));
        }
    }
}

// Sleeps to the microsecond without holding the core. A tick is 10 ms, too
// coarse for the flip wait, and busy-waiting it starved the USB host tasks
// that share core 1.
static SemaphoreHandle_t   sleep_done  = NULL;
static esp_timer_handle_t  sleep_timer = NULL;

static void sleep_timer_cb(void* arg) {
    (void)arg;
    xSemaphoreGive(sleep_done);
}

static void sleep_us(uint32_t us) {
    if (sleep_timer == NULL) {
        sleep_done = xSemaphoreCreateBinary();
        const esp_timer_create_args_t args = {.callback = sleep_timer_cb, .name = "flip-wait"};
        if (sleep_done == NULL || esp_timer_create(&args, &sleep_timer) != ESP_OK) {
            esp_rom_delay_us(us);
            return;
        }
    }
    if (us < 50 || esp_timer_start_once(sleep_timer, us) != ESP_OK) {
        esp_rom_delay_us(us);
        return;
    }
    xSemaphoreTake(sleep_done, portMAX_DELAY);
}

static void present_now(const uint16_t* picture, const layout_t* offered) {
    if (picture == NULL || offered->width == 0) {
        return;
    }

    // With two buffers draw off screen; with one, into the visible one, where
    // a picture may show a seam while it changes.
    uint16_t* draw_fb   = panel_fb_back != NULL ? panel_fb_back : (panel_fb != NULL ? panel_fb : scratch);
    area_t*   draw_area = panel_fb_back != NULL ? &area_back : (panel_fb != NULL ? &area_front : &area_scratch);
    if (draw_fb == NULL) {
        return;
    }

    // With one buffer the drawing starts right after a refresh, when the panel
    // tells it: that leaves the most time before the panel reads the picture.
    const bool one_buffer = panel_fb != NULL && panel_fb_back == NULL && tpk_panel_refresh_available();
    if ((panel_fb_back != NULL || one_buffer) && last_flip_us != 0) {
        // The refresh after the last flip: given already when it came while
        // this task waited for a picture
        const bool freed = tpk_panel_refresh_available() && tpk_panel_refresh_wait(FLIP_SIGNAL_MS);
        if (!freed) {
            static bool told;
            if (tpk_panel_refresh_available()) {
                stats.signal_timeouts++;
            }
            if (tpk_panel_refresh_available() && !told) {
                ESP_LOGW(TAG, "No refresh signal in %d ms: fixed flip wait", FLIP_SIGNAL_MS);
                told = true;
            }
            int64_t wait = FLIP_SETTLE_US - (esp_timer_get_time() - last_flip_us);
            if (wait > 0) {
                sleep_us((uint32_t)wait);
            }
        }
    }

    layout_t l       = *offered;
    bool     drawn   = false;
    bool     painted = false;
    while (!drawn) {
        if (ppa_client == NULL) {
            // Whole-pixel scale for the CPU path; the picture was offered
            // when the PPA still worked.
            fit(&l, l.width, l.height, l.stride);
        }
        painted |= letterbox(draw_fb, draw_area, &l);
        if (ppa_client == NULL) {
            present_cpu(picture, draw_fb + l.offset_y * panel_width + l.offset_x, panel_width, &l);
            break;
        }
        ppa_srm_oper_config_t operation = {
            .in =
                {
                    .buffer         = picture,
                    .pic_w          = l.stride,
                    .pic_h          = l.height,
                    .block_w        = l.width,
                    .block_h        = l.height,
                    .block_offset_x = 0,
                    .block_offset_y = 0,
                    .srm_cm         = PPA_SRM_COLOR_MODE_RGB565,
                },
            .out =
                {
                    .buffer         = draw_fb,
                    .buffer_size    = panel_width * panel_height * sizeof(uint16_t),
                    .pic_w          = panel_width,
                    .pic_h          = panel_height,
                    .block_offset_x = l.offset_x,
                    .block_offset_y = l.offset_y,
                    .srm_cm         = PPA_SRM_COLOR_MODE_RGB565,
                },
            .rotation_angle = ppa_rotation,
            .scale_x        = l.scale,
            .scale_y        = l.scale_tall,
            .mode           = PPA_TRANS_MODE_BLOCKING,
        };
        esp_err_t res = ppa_do_scale_rotate_mirror(ppa_client, &operation);
        if (res == ESP_OK) {
            drawn = true;
        } else {
            ESP_LOGW(TAG, "PPA operation failed (%s), falling back to the CPU", esp_err_to_name(res));
            ppa_unregister_client(ppa_client);
            ppa_client = NULL;
            fit(&current, current.width, current.height, current.stride);
        }
    }

    if (overlay_fn != NULL) {
        static const int degrees[] = {0, 90, 180, 270};
        overlay_fn(picture, draw_fb, panel_width, panel_height, degrees[ppa_rotation & 3], overlay_ctx);
    }

    // For the driver's own buffers this writes the cache back and flips to the
    // buffer instead of copying it. Only the drawn band needs to go out; a
    // copy from the scratch buffer takes the new letterbox along.
    if (painted && draw_fb == scratch) {
        bsp_display_blit(0, 0, panel_width, panel_height, draw_fb);
    } else {
        bsp_display_blit(0, l.offset_y, panel_width, l.offset_y + l.blit_height, draw_fb + l.offset_y * panel_width);
    }
    // A flip completes at once. A copy from the scratch buffer runs in the
    // background, and the next frame must not draw into it before it is done.
    bsp_display_wait(UINT32_MAX);
    tpk_panel_refresh_clear();  // after the flip, not before: an older signal does not count
    last_flip_us = esp_timer_get_time();
    stats.presented++;

    if (panel_fb_back != NULL) {
        uint16_t* previous      = panel_fb;
        panel_fb                = panel_fb_back;
        panel_fb_back           = previous;
        const area_t area_spare = area_front;
        area_front              = area_back;
        area_back               = area_spare;
    }
}

// The present task: it scales, rotates and flips pictures while the game
// renders the next ones. A mailbox of one: a picture offered while another
// waits replaces it, so the game never waits for the panel and the panel
// always gets the newest picture.
static TaskHandle_t             present_task = NULL;
static const uint16_t* volatile pending      = NULL;  // offered, not yet taken
static layout_t                 pending_layout;        // its size, under mailbox_lock
static const uint16_t* volatile reading      = NULL;  // the PPA reads it now
static const uint16_t*          shown        = NULL;  // the last one that went to the panel
static layout_t                 shown_layout;          // its size, under mailbox_lock
static portMUX_TYPE             mailbox_lock = portMUX_INITIALIZER_UNLOCKED;

static void present_task_entry(void* arg) {
    (void)arg;
    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        for (;;) {
            taskENTER_CRITICAL(&mailbox_lock);
            const uint16_t* picture = pending;
            const layout_t  layout  = pending_layout;
            pending                 = NULL;
            reading                 = picture;
            taskEXIT_CRITICAL(&mailbox_lock);
            if (picture == NULL) {
                break;
            }
            present_now(picture, &layout);
            taskENTER_CRITICAL(&mailbox_lock);
            reading      = NULL;
            shown        = picture;
            shown_layout = layout;
            taskEXIT_CRITICAL(&mailbox_lock);
        }
    }
}

static void offer(const uint16_t* picture, const layout_t* layout) {
    if (present_task == NULL &&
        xTaskCreatePinnedToCore(present_task_entry, CONFIG_TPK_DISPLAY_TASK_NAME, CONFIG_TPK_DISPLAY_TASK_STACK, NULL,
                                CONFIG_TPK_DISPLAY_TASK_PRIORITY, &present_task,
                                CONFIG_TPK_DISPLAY_TASK_CORE) != pdPASS) {
        ESP_LOGW(TAG, "No present task, presenting on the caller's thread");
        present_task = NULL;
        present_now(picture, layout);
        shown        = picture;
        shown_layout = *layout;
        return;
    }
    taskENTER_CRITICAL(&mailbox_lock);
    if (pending != NULL) {
        stats.replaced++;  // the panel never shows that one
    }
    pending        = picture;
    pending_layout = *layout;
    taskEXIT_CRITICAL(&mailbox_lock);
    xTaskNotifyGive(present_task);
}

void tpk_display_present_async(const uint16_t* picture) {
    offer(picture, &current);
}

esp_err_t tpk_display_present_async_sized(const uint16_t* picture, size_t width, size_t height, size_t stride) {
    layout_t        layout;
    const esp_err_t res = fit(&layout, width, height, stride != 0 ? stride : width);
    if (res != ESP_OK) {
        return res;
    }
    offer(picture, &layout);
    return ESP_OK;
}

void tpk_display_set_overlay(tpk_display_overlay_fn fn, void* ctx) {
    overlay_ctx = ctx;
    overlay_fn  = fn;
}

bool tpk_display_picture_busy(const uint16_t* picture) {
    taskENTER_CRITICAL(&mailbox_lock);
    // Both are NULL while nothing is shown, and no picture is not a busy one
    const bool busy = picture != NULL && (picture == pending || picture == reading);
    taskEXIT_CRITICAL(&mailbox_lock);
    return busy;
}

bool tpk_display_present_wait_ms(uint32_t ms) {
    const int64_t until = ms == UINT32_MAX ? INT64_MAX : esp_timer_get_time() + (int64_t)ms * 1000;
    for (;;) {
        taskENTER_CRITICAL(&mailbox_lock);
        const bool idle = pending == NULL && reading == NULL;
        taskEXIT_CRITICAL(&mailbox_lock);
        if (idle) {
            return true;
        }
        if (esp_timer_get_time() >= until) {
            return false;
        }
        vTaskDelay(1);
    }
}

void tpk_display_present_wait(void) {
    tpk_display_present_wait_ms(UINT32_MAX);
}

void tpk_display_present(const uint16_t* picture) {
    tpk_display_present_async(picture);
    tpk_display_present_wait();
}

void tpk_display_get_stats(tpk_display_stats_t* out) {
    taskENTER_CRITICAL(&mailbox_lock);
    *out = stats;
    taskEXIT_CRITICAL(&mailbox_lock);
}

// The dump, for a run with nobody at the badge: proof of the picture when
// the camera shows nothing. From tanmatsu-descent2 (sdl12_video_dump(),
// 91934e3): a text line "width height", then the RGB565 pixels as they are
// in memory. tools/shot2png.py makes a PNG of the file.
esp_err_t tpk_display_dump_picture(const char* path, const uint16_t* picture, size_t width, size_t height,
                                   size_t stride, bool hardware_wrote) {
    if (path == NULL || picture == NULL || width == 0 || height == 0) {
        return ESP_ERR_INVALID_ARG;
    }
    if (stride == 0) {
        stride = width;
    }
    if (hardware_wrote) {
        // The PPA or a DMA wrote these pixels: the CPU's cache may hold older
        // ones. Only whole cache lines can be dropped, and only when no line
        // is shared with other data: a buffer of tpk_display_alloc_buffer().
        const size_t bytes = align_up(((height - 1) * stride + width) * sizeof(uint16_t));
        if ((uintptr_t)picture % BUFFER_ALIGNMENT != 0 ||
            esp_cache_msync((void*)picture, bytes, ESP_CACHE_MSYNC_FLAG_DIR_M2C) != ESP_OK) {
            ESP_LOGW(TAG, "Dump of %p: the cache was not refreshed, the pixels can be old", picture);
        }
    }
    FILE* f = fopen(path, "wb");
    if (f == NULL) {
        return ESP_FAIL;
    }
    bool ok = fprintf(f, "%u %u\n", (unsigned)width, (unsigned)height) > 0;
    if (stride == width) {
        ok = ok && fwrite(picture, sizeof(uint16_t), width * height, f) == width * height;
    } else {
        for (size_t y = 0; y < height && ok; y++) {
            ok = fwrite(picture + y * stride, sizeof(uint16_t), width, f) == width;
        }
    }
    ok = fclose(f) == 0 && ok;
    return ok ? ESP_OK : ESP_FAIL;
}

esp_err_t tpk_display_dump(const char* path, bool hardware_wrote) {
    tpk_display_present_wait_ms(500);
    taskENTER_CRITICAL(&mailbox_lock);
    const uint16_t* picture = shown;
    const layout_t  layout  = shown_layout;
    taskEXIT_CRITICAL(&mailbox_lock);
    if (picture == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    return tpk_display_dump_picture(path, picture, layout.width, layout.height, layout.stride, hardware_wrote);
}
