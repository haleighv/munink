/*
 * charge.c
 *
 * See charge.h.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#define LOG_TAG "charge"
#include "charge.h"
#include "board.h"
#include "log.h"
#include "task_display.h"
#include "task_led.h"
#include "task_utilities.h"

#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

static charge_policy_s   policy;
static charge_status_s   status;
static bool              ready;
static SemaphoreHandle_t lock;      /* CLI and task_charge both call in */

/* Combine the temperature decision with the by-hand settings and write
 * whatever changed. First call writes everything. */
static void apply(bq25180_s *chg, charge_decision_s d, bool force)
{
    if (status.manual_off) {
        d.enable = false;
    }
    if (status.manual_max_ma != 0 && d.current_ma > status.manual_max_ma) {
        d.current_ma = status.manual_max_ma;
    }
    int32_t err = 0;
    if (force || d.voltage_mv != status.applied.voltage_mv) {
        err = bq25180_set_charge_voltage_mv(chg, d.voltage_mv);
    }
    /* Current before enable: the register holds both, and writing the
     * current keeps whatever the disable bit says */
    if (err == 0 && (force || d.current_ma != status.applied.current_ma)) {
        err = bq25180_set_charge_current_ma(chg, d.current_ma);
    }
    if (err == 0 && (force || d.enable != status.applied.enable)) {
        err = bq25180_set_charging(chg, d.enable);
    }
    if (err != 0) {
        LOG_E("charger write: %s", strerror(-err));
        return;     /* leave status.applied as it was: retried next pass */
    }
    bool too_hot_or_cold = (d.zone == CHARGE_ZONE_HOT || d.zone == CHARGE_ZONE_COLD);
    if (too_hot_or_cold && d.zone != status.applied.zone) {
        (void)led_event(LED_EVENT_ERROR);
    }
    if (force || d.zone != status.applied.zone || d.enable != status.applied.enable ||
        d.current_ma != status.applied.current_ma) {
        LOG_I("%s: %s, %u mA, %u mV", charge_zone_name(d.zone), d.enable ? "charging allowed" : "charging off",
              d.current_ma, d.voltage_mv);
    }
    status.applied = d;
}

static void read_temperature(void)
{
    tmp1075_s *t = board_temperature();
    status.temp_ok = (t != NULL) && tmp1075_read_mc(t, &status.temp_mc) == 0;
}

/* Log what the charger flagged since the last pass; any of it is an error
 * on the light */
static void log_faults(bq25180_s *chg)
{
    bq25180_flags_s f;
    bq25180_status_s st;
    bool fault = false;
    if (bq25180_read_flags(chg, &f) == 0) {
        if (f.input_overvoltage)   { LOG_W("USB over voltage"); fault = true; }
        if (f.battery_overcurrent) { LOG_W("battery over current"); fault = true; }
        if (f.battery_uvlo)        { LOG_W("battery under voltage lockout"); fault = true; }
        if (f.thermal_regulation)  { LOG_W("charger hot, current reduced"); fault = true; }
        if (f.ts_fault)            { LOG_W("charger thermistor fault"); fault = true; }
    }
    if (board_charger_status(&st) == 0 && st.safety_timer_fault) {
        LOG_W("charge safety timer ran out; replug USB to restart");
        fault = true;
    }
    if (fault) {
        (void)led_event(LED_EVENT_ERROR);
    }
}

/* Charging or full on the light, while USB is in */
void charge_update_led(void)
{
    bq25180_status_s st;
    if (board_charger_status(&st) != 0) {
        return;
    }
    led_power_t p = LED_POWER_BATTERY;
    if (st.input_good) {
        if (st.charge == BQ25180_CHARGE_CONSTANT_CURRENT || st.charge == BQ25180_CHARGE_CONSTANT_VOLTAGE) {
            p = LED_POWER_CHARGING;
        } else if (st.charge == BQ25180_CHARGE_DONE && status.applied.enable && !status.manual_off) {
            p = LED_POWER_FULL;     /* "done or off": only full if charging is allowed */
        }
    }
    (void)led_set_power(p);
}

/* Two passes in a row on battery at or under the limit: show it, then the
 * display task turns the unit off (ship mode; USB turns it back on) */
static void check_low_battery(void)
{
    static uint8_t low_passes;
    static bool    done;
    board_battery_s b;
    board_battery(&b);
    bool low = (b.usb != 1) &&
               ((b.percent >= 0 && b.percent <= CHARGE_LOW_PERCENT) || (b.mv > 0 && b.mv < CHARGE_LOW_MV));
    low_passes = low ? low_passes + 1 : 0;
    if (low_passes >= 2 && !done) {
        done = true;
        LOG_W("battery low (%ld %%, %ld mV): turning off", (long)b.percent, (long)b.mv);
        (void)led_event(LED_EVENT_LOW_BATTERY);
        (void)display_request(DISP_REQ_LOW_BATTERY);
    }
}

/* The gauge keeps RCOMP and alerts only while it has power. RI (reset)
 * means they're back at defaults. */
static void gauge_upkeep(void)
{
    max17048_s *g = board_gauge();
    if (g == NULL) {
        return;
    }
    uint8_t alerts;
    if (max17048_read_alerts(g, &alerts) == 0 && (alerts & MAX17048_ALERT_RESET)) {
        LOG_I("fuel gauge was reset, settings reapplied");
        (void)max17048_clear_alerts(g, MAX17048_ALERT_RESET);
    }
    if (status.temp_ok) {
        (void)max17048_compensate_temperature(g, status.temp_mc, MAX17048_RCOMP0_DEFAULT,
                                              MAX17048_TEMPCO_UP_X100, MAX17048_TEMPCO_DOWN_X100);
    }
}

void charge_init(void)
{
    bq25180_s *chg = board_charger();
    if (chg == NULL || ready) {
        return;
    }
    lock = xSemaphoreCreateMutex();
    configASSERT(lock != NULL);
    charge_policy_init(&policy, CHARGE_CURRENT_MA, CHARGE_VOLTAGE_MV);

    /* A full charge at 300 mA takes about 7 h; the 6 h default would stop
     * it short. 12 h, and slowed further while the input is limited. */
    int32_t err = bq25180_set_safety_timer(chg, BQ25180_SAFETY_TIMER_12H, true);
    if (err != 0) {
        LOG_E("safety timer: %s", strerror(-err));
    }
    read_temperature();
    apply(chg, charge_policy_update(&policy, status.temp_mc, status.temp_ok), true);
    gauge_upkeep();
    ready = true;
}

void charge_check(void)
{
    bq25180_s *chg = board_charger();
    if (!ready || chg == NULL) {
        return;
    }
    xSemaphoreTake(lock, portMAX_DELAY);
    read_temperature();
    apply(chg, charge_policy_update(&policy, status.temp_mc, status.temp_ok), false);
    log_faults(chg);
    gauge_upkeep();
    xSemaphoreGive(lock);
    charge_update_led();
    check_low_battery();
}

void charge_prepare_sleep(void)
{
    bq25180_s *chg = board_charger();
    if (!ready || chg == NULL) {
        return;
    }
    xSemaphoreTake(lock, portMAX_DELAY);
    charge_decision_s d = charge_policy_settings(&policy, CHARGE_ZONE_UNKNOWN);
    if (status.applied.zone == CHARGE_ZONE_COLD || status.applied.zone == CHARGE_ZONE_HOT) {
        d = status.applied;     /* already off: stay off */
    }
    apply(chg, d, false);
    xSemaphoreGive(lock);
}

void charge_set_manual(bool off, uint16_t max_ma)
{
    bq25180_s *chg = board_charger();
    if (!ready || chg == NULL) {
        return;
    }
    xSemaphoreTake(lock, portMAX_DELAY);
    status.manual_off = off;
    status.manual_max_ma = max_ma;
    apply(chg, charge_policy_settings(&policy, policy.zone), false);
    xSemaphoreGive(lock);
}

void charge_get_status(charge_status_s *out)
{
    if (!ready) {
        memset(out, 0, sizeof(*out));
        out->applied.zone = CHARGE_ZONE_UNKNOWN;
        return;
    }
    xSemaphoreTake(lock, portMAX_DELAY);
    *out = status;
    xSemaphoreGive(lock);
}

void task_charge(void *arg)
{
    (void)arg;
    task_sync();
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(CHARGE_CHECK_S * 1000));
        charge_check();
    }
}
