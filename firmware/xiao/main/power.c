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
#include "charge.h"
#include "log.h"
#include "log_sink.h"

#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_sleep.h"
#include "esp_attr.h"
#include "esp_system.h"

#include <string.h>

/* Survives deep sleep, cleared on power-on and reset */
static RTC_DATA_ATTR bool off;
static bool was_off;
static bool timer_wake;     /* this boot is a backup timer wake, no motion */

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
#ifdef PIN_BTN2
        if (esp_sleep_get_ext1_wakeup_status() & (1ULL << PIN_BTN2)) {
            LOG_I("boot: button pressed%s", was_off ? ", turning on" : "");
            return;
        }
#endif
        LOG_I("boot: %s", was_off ? "shaken awake from shutdown" : "woke on motion");
    } else if (causes & BIT(ESP_SLEEP_WAKEUP_TIMER)) {
        timer_wake = true;
        LOG_I("boot: backup timer, re-arming the accelerometer");
    } else {
        LOG_I("boot: woke from deep sleep, causes 0x%lx", (unsigned long)causes);
    }
}

/* Hold both chip selects at their idle high through deep sleep, so noise
 * on the floating SCK/MOSI lines can't clock a write into either part.
 * spi_bus_init() releases them on the next boot. */
static void hold_chip_selects(void)
{
#ifdef PIN_ACCEL_CS
    gpio_hold_en(PIN_EPD_CS);
    gpio_hold_en(PIN_ACCEL_CS);
#else
    /* Rev A: the panel is unpowered in sleep, and a CS held high would
     * back-power it. Switch it off and let every line float. */
    (void)board_epd_power(false);
#endif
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
#ifdef PIN_BTN2
    /* The J8 button wakes it too. The C6 takes a level per pin: the
     * accelerometer is active high, the button (R20 pull-up) active low. */
    err = esp_sleep_enable_ext1_wakeup_io(1ULL << PIN_BTN2, ESP_EXT1_WAKEUP_ANY_LOW);
    if (err != ESP_OK) {
        LOG_E("button wake: %s", esp_err_to_name(err));     /* motion still wakes it */
    }
#endif
    /* Backup: see POWER_CHECK_S. Charging on USB, wake sooner so the
     * temperature limits get rechecked (charge.h). */
    board_battery_s b;
    board_battery(&b);
    uint32_t check_s = (b.usb == 1) ? POWER_CHECK_CHARGING_S : POWER_CHECK_S;
    esp_sleep_enable_timer_wakeup((uint64_t)check_s * 1000000ULL);
    board_prepare_sleep();
    hold_chip_selects();

    LOG_I("deep sleep, wake on motion over %u mg", thresh_mg);
    log_sink_flush();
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

void power_check_wake(void)
{
    if (!timer_wake) {
        return;
    }
    /* Back to sleep in the mode it was in. Only returns if arming failed. */
    esp_err_t err = was_off ? power_shutdown() : power_deep_sleep();
    LOG_W("re-arm failed (%s): booting normally", esp_err_to_name(err));
    timer_wake = false;
}

esp_err_t power_ship_mode(void)
{
    bq25180_s *chg = board_charger();
    if (chg == NULL) {
        return ESP_ERR_NOT_SUPPORTED;
    }
    board_battery_s b;
    board_battery(&b);
    if (b.usb == 1) {
        return ESP_ERR_INVALID_STATE;   /* USB would bring it straight back */
    }
    board_prepare_sleep();
    (void)board_epd_power(false);
    LOG_I("ship mode: off until the button or USB");
    log_sink_flush();
    int32_t rc = bq25180_enter_ship_mode(chg);
    if (rc != 0) {
        LOG_E("ship mode: %s", strerror(-rc));
        return ESP_FAIL;
    }
    /* The charger cuts power on its own time. Still running after that
     * means USB (even a flickering connection) brought it straight back. */
    vTaskDelay(pdMS_TO_TICKS(POWER_SHIP_WAIT_MS));
    LOG_W("still powered after ship mode: USB present?");
    charge_check();     /* undo the sleep settings */
    return ESP_ERR_INVALID_STATE;
}
