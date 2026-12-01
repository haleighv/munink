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
#include "spi_bus.h"
#include "splash.h"
#include "ssd1680.h"
#include "task_init.h"

#include "esp_app_desc.h"
#include "esp_err.h"
#include "esp_sleep.h"
#include "nvs_flash.h"

/* Splash on power-up only, not on deep sleep wakes: a full refresh is
 * ~3 s and a few mA, too slow and costly for every tap. Runs before the
 * tasks start, so nothing else is using the panel yet. */
static void show_splash(void)
{
    if (esp_sleep_get_wakeup_cause() != ESP_SLEEP_WAKEUP_UNDEFINED) {
        return;
    }
    esp_err_t err = ssd1680_init();
    if (err == ESP_OK) {
        err = ssd1680_write_frame(splash_frame);
    }
    if (err == ESP_OK) {
        err = ssd1680_refresh_full();
    }
    if (err == ESP_OK) {
        err = ssd1680_sleep();
    }
    if (err != ESP_OK) {
        LOG_W("splash skipped: %s", esp_err_to_name(err));    /* boot anyway */
    }
}

void app_main(void)
{
    LOG_I("munink %s", esp_app_get_description()->version);

    /* NVS holds the Wi-Fi config and RF calibration */
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);

    /* Shared by the display and accelerometer drivers */
    spi_bus_init();
    show_splash();

    task_init_run();
}
