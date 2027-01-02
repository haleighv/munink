/*
 * charge.h
 *
 * Charging and fuel gauge upkeep on rev A (the prototype has neither, and
 * every call here does nothing on it):
 * - temperature limits from lib/charge_policy, backing up the charger's
 *   own limits from RT1 on its TS pin
 * - charger faults logged, and the safety timer set for a 2000 mAh cell
 * - the gauge's temperature compensation kept current, and its settings
 *   put back if it reports a power-on reset
 *
 * task_charge runs charge_check() every CHARGE_CHECK_S. The CLI can cap
 * the current or turn charging off by hand; the temperature limits still
 * apply on top (manual settings can only make charging gentler).
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#ifndef CHARGE_H
#define CHARGE_H

#include <stdbool.h>
#include <stdint.h>
#include "charge_policy.h"

#ifdef __cplusplus
extern "C" {
#endif

#define CHARGE_CURRENT_MA   300     /* 0.15 C for the 2000 mAh cell */
#define CHARGE_VOLTAGE_MV   4200
#define CHARGE_CHECK_S      30
#define CHARGE_LOW_PERCENT  3       /* turn off at or under this, on battery */
#define CHARGE_LOW_MV       3350    /* or under this if the gauge has no % */

typedef struct {
    charge_decision_s applied;      /* what the charger is set to now */
    int32_t           temp_mc;
    bool              temp_ok;
    bool              manual_off;
    uint16_t          manual_max_ma;  /* 0 = no cap */
} charge_status_s;

/* After board_init(): set the charger up and apply the limits once */
void charge_init(void);

/* One pass: temperature, limits, faults, gauge upkeep, the light's
 * charging state, and the low battery turn-off */
void charge_check(void);

/* Charging / full / battery on the light, from the charger's status now
 * (task_button calls it on each charger interrupt) */
void charge_update_led(void);

/* Before deep sleep: nothing runs the limits while asleep, so if USB is
 * in, leave the charger on the gentle (unknown temperature) settings */
void charge_prepare_sleep(void);

/* CLI: by-hand cap and off switch; both take effect at once */
void charge_set_manual(bool off, uint16_t max_ma);

void charge_get_status(charge_status_s *out);

void task_charge(void *arg);

#ifdef __cplusplus
}
#endif

#endif /* CHARGE_H */
