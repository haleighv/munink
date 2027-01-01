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

static void log_faults(bq25180_s *chg)
{
    bq25180_flags_s f;
    bq25180_status_s st;
    if (bq25180_read_flags(chg, &f) == 0) {
        if (f.input_overvoltage)   { LOG_W("USB over voltage"); }
        if (f.battery_overcurrent) { LOG_W("battery over current"); }
        if (f.battery_uvlo)        { LOG_W("battery under voltage lockout"); }
        if (f.thermal_regulation)  { LOG_W("charger hot, current reduced"); }
    }
    if (bq25180_read_status(chg, &st) == 0 && st.safety_timer_fault) {
        LOG_W("charge safety timer ran out; replug USB to restart");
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
