// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
// The USB host as far as badge_hid_host.c names it. A test hands it reports,
// so none of this runs, and the linker drops what calls it.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#define ESP_INTR_FLAG_LEVEL1                 2
#define USB_HOST_LIB_EVENT_FLAGS_NO_CLIENTS 1
#define USB_HOST_LIB_EVENT_FLAGS_ALL_FREE   2
typedef struct {
    bool skip_phy_setup;
    int  intr_flags;
} usb_host_config_t;
typedef struct {
    int num_devices;
} usb_host_lib_info_t;
esp_err_t usb_host_install(const usb_host_config_t* config);
esp_err_t usb_host_uninstall(void);
esp_err_t usb_host_lib_info(usb_host_lib_info_t* info);
esp_err_t usb_host_lib_handle_events(uint32_t ticks, uint32_t* flags);
esp_err_t usb_host_device_free_all(void);
