/*
 * charge_policy.h
 *
 * Temperature limits for charging, in firmware, from the board temperature
 * sensor (TMP1075). A second layer: the BQ25180 already does the same in
 * hardware from RT1, the 10k NTC on its TS pin (which shares the pin with
 * the button). Both sense the board, not the cell: the packs have no
 * thermistor lead. This one also keeps working if a button press or a
 * stuck button hides the NTC from the charger.
 *
 * Zones (typical Li-ion pouch cell limits, JEITA style):
 *
 *   below  0 C   cold    no charging
 *    0 to 10 C   cool    half current, full voltage
 *   10 to 45 C   normal  full current, full voltage
 *   45 to 55 C   warm    half current, 4.10 V
 *   55 C and up  hot     no charging
 *
 * Leaving a zone back toward normal takes CHARGE_POLICY_HYSTERESIS_MC
 * past the edge, so it doesn't flap at a boundary. An unreadable sensor
 * gets the warm settings: still charges, but gently.
 *
 * Usage:
 *     charge_policy_s p;
 *     charge_policy_init(&p, 300, 4200);
 *     charge_decision_s d = charge_policy_update(&p, temp_mc, true);
 *     // apply d.enable, d.current_ma, d.voltage_mv to the charger
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#ifndef CHARGE_POLICY_H
#define CHARGE_POLICY_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define CHARGE_POLICY_COLD_MC           0
#define CHARGE_POLICY_COOL_MC           10000
#define CHARGE_POLICY_WARM_MC           45000
#define CHARGE_POLICY_HOT_MC            55000
#define CHARGE_POLICY_HYSTERESIS_MC     2000
#define CHARGE_POLICY_WARM_VOLTAGE_MV   4100

typedef enum {
    CHARGE_ZONE_COLD = 0,
    CHARGE_ZONE_COOL,
    CHARGE_ZONE_NORMAL,
    CHARGE_ZONE_WARM,
    CHARGE_ZONE_HOT,
    CHARGE_ZONE_UNKNOWN,        /* sensor didn't read */
} charge_zone_t;

typedef struct {
    charge_zone_t zone;
    bool          enable;
    uint16_t      current_ma;
    uint16_t      voltage_mv;
} charge_decision_s;

typedef struct {
    uint16_t      full_current_ma;
    uint16_t      full_voltage_mv;
    charge_zone_t zone;
    bool          started;
} charge_policy_s;

void charge_policy_init(charge_policy_s *p, uint16_t full_current_ma, uint16_t full_voltage_mv);

/* Feed the latest temperature. temp_ok false = the sensor didn't read. */
charge_decision_s charge_policy_update(charge_policy_s *p, int32_t temp_mc, bool temp_ok);

/* Settings for a zone, without changing the policy's state */
charge_decision_s charge_policy_settings(const charge_policy_s *p, charge_zone_t zone);

const char *charge_zone_name(charge_zone_t zone);

#ifdef __cplusplus
}
#endif

#endif /* CHARGE_POLICY_H */
