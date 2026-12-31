// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// The panel's refresh signal, for display.c's flip: after a flip, the old
// framebuffer is free once the refresh has started on the new one. Before
// this, display.c waited a fixed 16.8 ms after each flip (one 60 Hz refresh).
// tanmatsu-port-kit: tanmatsu-snes components/snes/port/panel_refresh.c
// (8a0f99a), copied there from tanmatsu-amiga components/port/panel_refresh.c
// (869ea44). From tanmatsu-devilutionx components/devilutionx/port/panel_refresh.c
// (MIT), where it took Diablo from 34 to 40 frames a second (the port-game
// skill, display.md, "Past the ceiling").
//
// The DPI driver has one set of event callbacks, and badge-bsp 2.0.3 holds
// it: its on_color_trans_done releases what bsp_display_blit() waits on.
// This file is linked with -Wl,--wrap=esp_lcd_dpi_panel_register_event_callbacks
// (components/tpk_display/CMakeLists.txt), so the BSP's registration lands here.
// Its callbacks are kept, and the driver gets IRAM trampolines that call
// the BSP's callback and then give the refresh semaphore. After
// nullislandspace/tanmatsu-graceloader main/display_callbacks.c (MIT).
//
// Below chip revision 3, which the badge builds for, on_refresh_done comes
// from the DMA interrupt that restarts the refresh with the buffer selected
// last (ESP-IDF v6.0.2 components/esp_lcd/dsi/esp_lcd_panel_dpi.c). ESP-IDF
// v6.1 calls it on_frame_buf_complete, at the same place, and keeps the old
// name for the same field.

#include "tpk_panel_refresh.h"

#include "esp_attr.h"
#include "esp_idf_version.h"
#include "esp_lcd_mipi_dsi.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

#if ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(6, 1, 0)
#define REFRESH_CALLBACK on_frame_buf_complete
typedef esp_lcd_dpi_panel_frame_buf_complete_cb_t refresh_cb_t;
#else
#define REFRESH_CALLBACK on_refresh_done
typedef esp_lcd_dpi_panel_refresh_done_cb_t refresh_cb_t;
#endif

static char const TAG[] = "tpk_panel_refresh";

esp_err_t __real_esp_lcd_dpi_panel_register_event_callbacks(esp_lcd_panel_handle_t                     panel,
                                                            esp_lcd_dpi_panel_event_callbacks_t const* cbs,
                                                            void*                                      user_ctx);

// Read by the trampolines in interrupt context: keep in internal RAM.
static DRAM_ATTR esp_lcd_dpi_panel_color_trans_done_cb_t bsp_color_trans_done;
static DRAM_ATTR refresh_cb_t                            bsp_refresh_done;
static DRAM_ATTR void*                                   bsp_ctx;
static DRAM_ATTR SemaphoreHandle_t                       refresh_sem;
static StaticSemaphore_t                                 refresh_sem_buffer;
static bool                                              active;

// The gaps between the signals (tpk_panel_refresh_stats()), counted in the
// interrupt: about 60 times a second, a clock read and a few sums.
static DRAM_ATTR tpk_panel_refresh_stats_t gaps;
static DRAM_ATTR int64_t                   gap_from;  // the signal before, 0: none yet
static DRAM_ATTR portMUX_TYPE              gap_lock = portMUX_INITIALIZER_UNLOCKED;

static IRAM_ATTR bool trampoline_color_trans_done(esp_lcd_panel_handle_t panel, esp_lcd_dpi_panel_event_data_t* edata,
                                                  void* user_ctx)
{
    (void)user_ctx;
    return bsp_color_trans_done != NULL && bsp_color_trans_done(panel, edata, bsp_ctx);
}

static IRAM_ATTR bool trampoline_refresh_done(esp_lcd_panel_handle_t panel, esp_lcd_dpi_panel_event_data_t* edata,
                                              void* user_ctx)
{
    (void)user_ctx;
    const int64_t now = esp_timer_get_time();
    portENTER_CRITICAL_ISR(&gap_lock);
    if (gap_from != 0) {
        const uint32_t gap = (uint32_t)(now - gap_from);
        gaps.refreshes++;
        gaps.sum_us += gap;
        if (gap >= CONFIG_TPK_DISPLAY_LATE_REFRESH_US) {
            gaps.late++;
        }
        if (gap > gaps.longest_us) {
            gaps.longest_us = gap;
        }
        if (gap < gaps.shortest_us || gaps.shortest_us == 0) {
            gaps.shortest_us = gap;
        }
    }
    gap_from = now;
    portEXIT_CRITICAL_ISR(&gap_lock);
    bool need_yield = bsp_refresh_done != NULL && bsp_refresh_done(panel, edata, bsp_ctx);
    BaseType_t woken = pdFALSE;
    xSemaphoreGiveFromISR(refresh_sem, &woken);
    return need_yield || woken == pdTRUE;
}

esp_err_t __wrap_esp_lcd_dpi_panel_register_event_callbacks(esp_lcd_panel_handle_t                     panel,
                                                            esp_lcd_dpi_panel_event_callbacks_t const* cbs,
                                                            void*                                      user_ctx)
{
    if (refresh_sem == NULL) {
        refresh_sem = xSemaphoreCreateBinaryStatic(&refresh_sem_buffer);
    }
    bsp_color_trans_done = cbs != NULL ? cbs->on_color_trans_done : NULL;
    bsp_refresh_done     = cbs != NULL ? cbs->REFRESH_CALLBACK : NULL;
    bsp_ctx              = user_ctx;
    const esp_lcd_dpi_panel_event_callbacks_t ours = {
        .on_color_trans_done = trampoline_color_trans_done,
        .REFRESH_CALLBACK    = trampoline_refresh_done,
    };
    esp_err_t res = __real_esp_lcd_dpi_panel_register_event_callbacks(panel, &ours, NULL);
    if (res != ESP_OK) {
        // Give the BSP what it asked for, so that its blit still works.
        ESP_LOGW(TAG, "No refresh callback (%s): fixed flip wait", esp_err_to_name(res));
        active = false;
        return __real_esp_lcd_dpi_panel_register_event_callbacks(panel, cbs, user_ctx);
    }
    active = true;
    return ESP_OK;
}

bool tpk_panel_refresh_available(void)
{
    return active;
}

void tpk_panel_refresh_clear(void)
{
    if (active) {
        xSemaphoreTake(refresh_sem, 0);
    }
}

bool tpk_panel_refresh_wait(uint32_t timeout_ms)
{
    return active && xSemaphoreTake(refresh_sem, pdMS_TO_TICKS(timeout_ms)) == pdTRUE;
}

void tpk_panel_refresh_stats(tpk_panel_refresh_stats_t* out, bool restart)
{
    portENTER_CRITICAL(&gap_lock);
    *out = gaps;
    if (restart) {
        gaps = (tpk_panel_refresh_stats_t){0};
    }
    portEXIT_CRITICAL(&gap_lock);
}
