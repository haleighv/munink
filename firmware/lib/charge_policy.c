/*
 * charge_policy.c
 *
 * See charge_policy.h.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#include "charge_policy.h"

#include <stddef.h>

void charge_policy_init(charge_policy_s *p, uint16_t full_current_ma, uint16_t full_voltage_mv)
{
    p->full_current_ma = full_current_ma;
    p->full_voltage_mv = full_voltage_mv;
    p->zone = CHARGE_ZONE_UNKNOWN;
    p->started = false;
}

/* Zone for a temperature with no history */
static charge_zone_t raw_zone(int32_t mc)
{
    if (mc < CHARGE_POLICY_COLD_MC) {
        return CHARGE_ZONE_COLD;
    }
    if (mc < CHARGE_POLICY_COOL_MC) {
        return CHARGE_ZONE_COOL;
    }
    if (mc < CHARGE_POLICY_WARM_MC) {
        return CHARGE_ZONE_NORMAL;
    }
    if (mc < CHARGE_POLICY_HOT_MC) {
        return CHARGE_ZONE_WARM;
    }
    return CHARGE_ZONE_HOT;
}

/* Moving toward normal (away from an extreme) must clear the edge by the
 * hysteresis; moving toward an extreme happens at the edge itself. */
static charge_zone_t next_zone(charge_zone_t cur, int32_t mc)
{
    charge_zone_t z = raw_zone(mc);
    if (cur == CHARGE_ZONE_UNKNOWN || z == cur) {
        return z;
    }
    if (cur < CHARGE_ZONE_NORMAL && z > cur) {
        /* warming out of cold or cool */
        return (raw_zone(mc - CHARGE_POLICY_HYSTERESIS_MC) > cur) ? raw_zone(mc - CHARGE_POLICY_HYSTERESIS_MC) : cur;
    }
    if (cur > CHARGE_ZONE_NORMAL && z < cur) {
        /* cooling out of warm or hot */
        return (raw_zone(mc + CHARGE_POLICY_HYSTERESIS_MC) < cur) ? raw_zone(mc + CHARGE_POLICY_HYSTERESIS_MC) : cur;
    }
    return z;
}

charge_decision_s charge_policy_settings(const charge_policy_s *p, charge_zone_t zone)
{
    charge_decision_s d = { zone, true, p->full_current_ma, p->full_voltage_mv };
    uint16_t half = (uint16_t)(p->full_current_ma / 2u);
    switch (zone) {
    case CHARGE_ZONE_COLD:
    case CHARGE_ZONE_HOT:
        d.enable = false;
        break;
    case CHARGE_ZONE_COOL:
        d.current_ma = half;
        break;
    case CHARGE_ZONE_NORMAL:
        break;
    case CHARGE_ZONE_WARM:
    case CHARGE_ZONE_UNKNOWN:
    default:
        d.current_ma = half;
        if (d.voltage_mv > CHARGE_POLICY_WARM_VOLTAGE_MV) {
            d.voltage_mv = CHARGE_POLICY_WARM_VOLTAGE_MV;
        }
        break;
    }
    return d;
}

charge_decision_s charge_policy_update(charge_policy_s *p, int32_t temp_mc, bool temp_ok)
{
    if (!temp_ok) {
        p->zone = CHARGE_ZONE_UNKNOWN;
    } else {
        p->zone = next_zone(p->started ? p->zone : CHARGE_ZONE_UNKNOWN, temp_mc);
    }
    p->started = true;
    return charge_policy_settings(p, p->zone);
}

const char *charge_zone_name(charge_zone_t zone)
{
    static const char *const names[] = { "cold", "cool", "normal", "warm", "hot", "unknown" };
    return ((size_t)zone < sizeof(names) / sizeof(names[0])) ? names[zone] : "?";
}
