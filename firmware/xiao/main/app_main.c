/*
 * app_main.c
 *
 * ESP-IDF entry point. Runs in the "main" task after the scheduler has
 * started. Brings up the shared services, starts the task table, then
 * returns, which deletes the main task.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#define LOG_TAG "main"
#include "log.h"
#include "power.h"
#include "spi_bus.h"
#include "task_init.h"
#include "adxl362.h"

#include "esp_app_desc.h"
#include "esp_err.h"
#include "nvs_flash.h"

void app_main(void)
{
    LOG_I("munink %s", esp_app_get_description()->version);
    power_log_wake();

    /* NVS holds the Wi-Fi config and RF calibration */
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);

    /* Shared by the display and accelerometer drivers */
    spi_bus_init();

    err = adxl362_init();
    if (err != ESP_OK) {
        LOG_E("accel init failed: %s", esp_err_to_name(err));
    }

    task_init_run();
}
