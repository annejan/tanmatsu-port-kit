// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// The menu's four doors to the badge (tpk_menu_port.h): the BSP's input
// queue for the keys and the power button, tpk_badge_hid for a USB gamepad
// and a USB mouse.
//
// The menu takes what is in the BSP's queue while it shows. An app that
// keeps a table of the keys that are down must forget them when it opens the
// menu: their releases go to the menu.

#include <string.h>
#include "badge_hid_host.h"
#include "bsp/input.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "tpk_menu_port.h"

bool tpk_menu_port_event(bsp_input_event_t* event) {
    static QueueHandle_t queue;
    if (queue == NULL && bsp_input_get_queue(&queue) != ESP_OK) {
        return false;
    }
    return queue != NULL && xQueueReceive(queue, event, 0) == pdTRUE;
}

void tpk_menu_port_usb(tpk_menu_usb_t* usb) {
    // badge_hid counts how far the mouse went since the start: the menu
    // wants how far since the call before
    static int        x, y, scroll;
    badge_hid_state_t state;
    badge_hid_look(&state);  // (no press is lost while a page is drawn)
    memset(usb, 0, sizeof(*usb));
    usb->pad    = state.gamepad_seen;
    usb->report = state.gamepad;
    if (state.mouse_seen) {
        usb->dx      = state.mouse_x - x;
        usb->dy      = state.mouse_y - y;
        usb->wheel   = state.mouse_scroll - scroll;
        usb->buttons = state.mouse.buttons.val & 3;
        usb->pressed = state.mouse_pressed & 3;
    }
    x      = state.mouse_x;
    y      = state.mouse_y;
    scroll = state.mouse_scroll;
}

uint32_t tpk_menu_port_ms(void) {
    return (uint32_t)(esp_timer_get_time() / 1000);
}

void tpk_menu_port_wait(void) {
    vTaskDelay(pdMS_TO_TICKS(10));
}
