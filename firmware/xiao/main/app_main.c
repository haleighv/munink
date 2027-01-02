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
#include "board.h"
#include "clock.h"
#include "crash.h"
#include "factory.h"
#include "log.h"
#include "log_sink.h"
#include "mode.h"
#include "power.h"
#include "settings.h"
#include "task_init.h"

#include "esp_app_desc.h"
#include "esp_err.h"
#include "nvs_flash.h"

#include <string.h>

void app_main(void)
{
    clock_init();                       /* time zone; wake time if the clock survived */
    log_sink_init();                    /* flash log, and wall time on log lines */
    LOG_I("munink %s", esp_app_get_description()->version);
    power_log_wake();
    crash_log_boot();                   /* warn if the last reset was a crash */

    /* NVS holds the Wi-Fi config and RF calibration */
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);

    /* Factory data (read-only partition): board ID, default API key */
    factory_init();
    const char *fb = factory_board();
    if (fb[0] != '\0' && strcmp(fb, BOARD_ID) != 0) {
        LOG_E("firmware is for board %s, but this unit is %s", BOARD_ID, fb);
    }

    /* RF switch, SPI bus, display, accelerometer, settings store */
    err = board_init();
    if (err != ESP_OK) {
        LOG_E("board init failed: %s", esp_err_to_name(err));
    }

    /* A backup timer wake re-arms the accelerometer and sleeps again */
    power_check_wake();

    settings_init(board_kvs());
    mode_init();                        /* normal, or setup if settings are missing */

    task_init_run();
}
