/*
 * mode.c
 *
 * Boot mode, see mode.h. A setup request survives the restart in RTC
 * memory that the bootloader doesn't initialize; a magic number tells a
 * real request from power-on garbage.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#define LOG_TAG "mode"
#include "mode.h"
#include "log.h"
#include "log_sink.h"
#include "settings.h"

#include <stdint.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_attr.h"
#include "esp_system.h"

#define SETUP_MAGIC     0x5E7095E7u

static RTC_NOINIT_ATTR uint32_t setup_request;
static app_mode_t mode;

void mode_init(void)
{
    bool requested = (setup_request == SETUP_MAGIC);
    setup_request = 0;

    if (requested) {
        mode = MODE_SETUP;
        LOG_I("setup mode (requested)");
    } else if (!settings_complete()) {
        mode = MODE_SETUP;
        LOG_I("setup mode (settings incomplete)");
    } else {
        mode = MODE_NORMAL;
    }
}

app_mode_t mode_get(void)
{
    return mode;
}

const char *mode_name(app_mode_t m)
{
    return (m == MODE_SETUP) ? "setup" : "normal";
}

void mode_restart_into_setup(void)
{
    setup_request = SETUP_MAGIC;
    mode_restart();
}

void mode_restart(void)
{
    vTaskDelay(pdMS_TO_TICKS(100));     /* let logs and the CLI reply go out */
    log_sink_flush();
    esp_restart();
}
