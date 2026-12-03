/*
 * power.c
 *
 * Deep sleep and wake-on-motion, see power.h.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#define LOG_TAG "power"
#include "power.h"
#include "board.h"
#include "log.h"

#include "driver/gpio.h"
#include "esp_sleep.h"
#include "esp_attr.h"
#include "esp_system.h"

#include <string.h>

/* Survives deep sleep, cleared on power-on and reset */
static RTC_DATA_ATTR bool off;
static bool was_off;

bool power_was_off(void)
{
    return was_off;
}

void power_log_wake(void)
{
    was_off = off;
    off = false;
    if (esp_reset_reason() != ESP_RST_DEEPSLEEP) {
        was_off = false;
        LOG_I("boot: reset reason %d", esp_reset_reason());
        return;
    }
    uint32_t causes = esp_sleep_get_wakeup_causes();
    if (causes & BIT(ESP_SLEEP_WAKEUP_EXT1)) {
        LOG_I("boot: %s", was_off ? "shaken awake from shutdown" : "woke on motion");
    } else {
        LOG_I("boot: woke from deep sleep, causes 0x%lx", (unsigned long)causes);
    }
}

/* Hold both chip selects at their idle high through deep sleep, so noise
 * on the floating SCK/MOSI lines can't clock a write into either part.
 * spi_bus_init() releases them on the next boot. */
static void hold_chip_selects(void)
{
    gpio_hold_en(PIN_EPD_CS);
    gpio_hold_en(PIN_ACCEL_CS);
}

/* Arm wake-on-motion at thresh_mg, enable the INT1 wake, deep sleep */
static esp_err_t sleep_until_motion(uint16_t thresh_mg)
{
    hal_accel_s *acc = board_accel();
    if (acc == NULL) {
        LOG_E("no accelerometer: nothing would wake it");
        return ESP_ERR_NOT_FOUND;
    }
    int32_t rc = hal_accel_arm_wake(acc, thresh_mg);
    if (rc != 0) {
        LOG_E("arm accel: %s", strerror(-rc));
        return ESP_FAIL;
    }

    /* ADXL362 INT1 is push-pull and latches high on motion, so a level
     * wake on high needs no pull resistor */
    esp_err_t err = esp_sleep_enable_ext1_wakeup_io(1ULL << PIN_ACCEL_INT1, ESP_EXT1_WAKEUP_ANY_HIGH);
    if (err != ESP_OK) {
        LOG_E("ext1 wake: %s", esp_err_to_name(err));
        return err;
    }
    hold_chip_selects();

    LOG_I("deep sleep, wake on motion over %u mg", thresh_mg);
    esp_deep_sleep_start();
    return ESP_FAIL;    /* not reached */
}

esp_err_t power_deep_sleep(void)
{
    off = false;
    return sleep_until_motion(POWER_WAKE_THRESH_MG);
}

esp_err_t power_shutdown(void)
{
    off = true;
    esp_err_t err = sleep_until_motion(POWER_SHAKE_THRESH_MG);
    off = false;        /* only reached if arming failed */
    return err;
}
