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
#include "adxl362.h"
#include "board.h"
#include "log.h"

#include "driver/gpio.h"
#include "esp_sleep.h"
#include "esp_system.h"

void power_log_wake(void)
{
    if (esp_reset_reason() != ESP_RST_DEEPSLEEP) {
        LOG_I("boot: reset reason %d", esp_reset_reason());
        return;
    }
    uint32_t causes = esp_sleep_get_wakeup_causes();
    if (causes & BIT(ESP_SLEEP_WAKEUP_EXT1)) {
        LOG_I("boot: woke on motion");
    } else {
        LOG_I("boot: woke from deep sleep, causes 0x%lx", (unsigned long)causes);
    }
}

esp_err_t power_deep_sleep(void)
{
    esp_err_t err = adxl362_arm_motion_wake(POWER_WAKE_THRESH_MG);
    if (err != ESP_OK) {
        LOG_E("arm accel: %s", esp_err_to_name(err));
        return err;
    }

    /* ADXL362 INT1 is push-pull and latches high on motion, so a level
     * wake on high needs no pull resistor */
    err = esp_sleep_enable_ext1_wakeup_io(1ULL << PIN_ACCEL_INT1, ESP_EXT1_WAKEUP_ANY_HIGH);
    if (err != ESP_OK) {
        LOG_E("ext1 wake: %s", esp_err_to_name(err));
        return err;
    }

    /* The SPI pins float once the chip is asleep. Hold both chip selects
     * at their idle high so noise on SCK/MOSI can't clock a write into
     * either part. spi_bus_init() releases them on the next boot. */
    gpio_hold_en(PIN_EPD_CS);
    gpio_hold_en(PIN_ACCEL_CS);

    LOG_I("deep sleep, wake on motion over %d mg", POWER_WAKE_THRESH_MG);
    esp_deep_sleep_start();
    return ESP_FAIL;    /* not reached */
}
