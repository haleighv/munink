/*
 * bq25180.c
 *
 * See bq25180.h.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#include "bq25180.h"

/* STAT0 */
#define STAT0_TS_OPEN           0x80
#define STAT0_CHG_SHIFT         5
#define STAT0_ILIM_ACTIVE       0x10
#define STAT0_VDPPM_ACTIVE      0x08
#define STAT0_VINDPM_ACTIVE     0x04
#define STAT0_THERMREG_ACTIVE   0x02
#define STAT0_VIN_PGOOD         0x01
/* STAT1 */
#define STAT1_VIN_OVP           0x80
#define STAT1_BUVLO             0x40
#define STAT1_TS_SHIFT          3
#define STAT1_SAFETY_TMR        0x04
#define STAT1_WAKE1             0x02
#define STAT1_WAKE2             0x01
/* ICHG_CTRL */
#define ICHG_CHG_DIS            0x80
#define ICHG_CODE_MASK          0x7F
/* CHARGECTRL0 */
#define CC0_IPRECHG             0x40
#define CC0_ITERM_MASK          0x30
#define CC0_ITERM_SHIFT         4
#define CC0_VINDPM_MASK         0x0C
#define CC0_VINDPM_SHIFT        2
#define CC0_THERM_REG_MASK      0x03
#define CC0_THERM_REG_100C      0x00
#define CC0_THERM_REG_OFF       0x03
/* CHARGECTRL1 */
#define CC1_IBAT_OCP_MASK       0xC0
#define CC1_IBAT_OCP_SHIFT      6
#define CC1_BUVLO_MASK          0x38
#define CC1_BUVLO_SHIFT         3
#define CC1_CHG_STATUS_MASK     0x04
#define CC1_ILIM_MASK           0x02
#define CC1_VDPM_MASK           0x01
/* IC_CTRL */
#define IC_TS_EN                0x80
#define IC_VLOWV_2800           0x40
#define IC_VRCH_200             0x20
#define IC_2XTMR_EN             0x10
#define IC_SAFETY_MASK          0x0C
#define IC_SAFETY_SHIFT         2
#define IC_WATCHDOG_MASK        0x03
/* TMR_ILIM */
#define TI_MR_LPRESS_MASK       0xC0
#define TI_MR_LPRESS_SHIFT      6
#define TI_MR_RESET_VIN         0x20
#define TI_AUTOWAKE_MASK        0x18
#define TI_AUTOWAKE_SHIFT       3
#define TI_ILIM_MASK            0x07
/* SHIP_RST */
#define SR_REG_RST              0x80
#define SR_EN_RST_SHIP_MASK     0x60
#define SR_SHUTDOWN             0x20
#define SR_SHIP                 0x40
#define SR_HW_RESET             0x60
#define SR_PB_LPRESS_MASK       0x18
#define SR_PB_LPRESS_SHIFT      3
#define SR_WAKE1_1S             0x04
#define SR_WAKE2_3S             0x02
#define SR_EN_PUSH              0x01
/* SYS_REG */
#define SYS_CTRL_MASK           0xE0
#define SYS_CTRL_SHIFT          5
#define SYS_MODE_MASK           0x0C
#define SYS_MODE_SHIFT          2
#define SYS_WATCHDOG_15S        0x02
#define SYS_VDPPM_DIS           0x01
/* TS_CONTROL */
#define TS_HOT_SHIFT            6
#define TS_COLD_SHIFT           4
#define TS_WARM_DIS             0x08
#define TS_COOL_DIS             0x04
#define TS_ICHG_FIFTH           0x02
#define TS_VRCG_200             0x01
/* MASK_ID */
#define MID_TS_MASK             0x80
#define MID_TREG_MASK           0x40
#define MID_BAT_MASK            0x20
#define MID_PG_MASK             0x10
#define MID_ID_MASK             0x0F

static int32_t rd(bq25180_s *d, uint8_t reg, uint8_t *v)
{
    return hal_i2c_read_regs(d->bus, BQ25180_ADDR, reg, v, 1);
}

static int32_t wr(bq25180_s *d, uint8_t reg, uint8_t v)
{
    return hal_i2c_write_reg(d->bus, BQ25180_ADDR, reg, v);
}

/* Read-modify-write: only the bits in mask change */
static int32_t update(bq25180_s *d, uint8_t reg, uint8_t mask, uint8_t val)
{
    uint8_t v;
    int32_t err = rd(d, reg, &v);
    if (err != 0) {
        return err;
    }
    return wr(d, reg, (uint8_t)((v & ~mask) | (val & mask)));
}

int32_t bq25180_init(bq25180_s *d, hal_i2c_s *bus)
{
    if (d == NULL || bus == NULL) {
        return -EINVAL;
    }
    d->bus = bus;
    uint8_t id;
    int32_t err = rd(d, BQ25180_REG_MASK_ID, &id);
    if (err != 0) {
        return err;
    }
    return ((id & MID_ID_MASK) == BQ25180_DEVICE_ID) ? 0 : -ENODEV;
}

int32_t bq25180_read_status(bq25180_s *d, bq25180_status_s *st)
{
    uint8_t s[2];
    if (st == NULL) {
        return -EINVAL;
    }
    int32_t err = hal_i2c_read_regs(d->bus, BQ25180_ADDR, BQ25180_REG_STAT0, s, 2);
    if (err != 0) {
        return err;
    }
    st->ts_open            = (s[0] & STAT0_TS_OPEN) != 0;
    st->charge             = (bq25180_charge_state_t)((s[0] >> STAT0_CHG_SHIFT) & 3);
    st->input_limit_active = (s[0] & STAT0_ILIM_ACTIVE) != 0;
    st->vdppm_active       = (s[0] & STAT0_VDPPM_ACTIVE) != 0;
    st->vindpm_active      = (s[0] & STAT0_VINDPM_ACTIVE) != 0;
    st->thermal_regulation = (s[0] & STAT0_THERMREG_ACTIVE) != 0;
    st->input_good         = (s[0] & STAT0_VIN_PGOOD) != 0;
    st->input_overvoltage  = (s[1] & STAT1_VIN_OVP) != 0;
    st->battery_uvlo       = (s[1] & STAT1_BUVLO) != 0;
    st->ts_zone            = (bq25180_ts_zone_t)((s[1] >> STAT1_TS_SHIFT) & 3);
    st->safety_timer_fault = (s[1] & STAT1_SAFETY_TMR) != 0;
    st->wake1              = (s[1] & STAT1_WAKE1) != 0;
    st->wake2              = (s[1] & STAT1_WAKE2) != 0;
    return 0;
}

int32_t bq25180_read_flags(bq25180_s *d, bq25180_flags_s *fl)
{
    uint8_t f;
    if (fl == NULL) {
        return -EINVAL;
    }
    int32_t err = rd(d, BQ25180_REG_FLAG0, &f);
    if (err != 0) {
        return err;
    }
    fl->ts_fault            = (f & 0x80) != 0;
    fl->input_limit         = (f & 0x40) != 0;
    fl->vdppm               = (f & 0x20) != 0;
    fl->vindpm              = (f & 0x10) != 0;
    fl->thermal_regulation  = (f & 0x08) != 0;
    fl->input_overvoltage   = (f & 0x04) != 0;
    fl->battery_uvlo        = (f & 0x02) != 0;
    fl->battery_overcurrent = (f & 0x01) != 0;
    return 0;
}

/* --- Charging --- */

int32_t bq25180_set_charging(bq25180_s *d, bool enable)
{
    return update(d, BQ25180_REG_ICHG_CTRL, ICHG_CHG_DIS, enable ? 0 : ICHG_CHG_DIS);
}

int32_t bq25180_set_charge_voltage_mv(bq25180_s *d, uint16_t mv)
{
    if (mv < 3500 || mv > 4650) {
        return -EINVAL;
    }
    return update(d, BQ25180_REG_VBAT_CTRL, 0x7F, (uint8_t)((mv - 3500 + 5) / 10));
}

int32_t bq25180_get_charge_voltage_mv(bq25180_s *d, uint16_t *mv)
{
    uint8_t v;
    int32_t err = rd(d, BQ25180_REG_VBAT_CTRL, &v);
    if (err == 0) {
        *mv = (uint16_t)(3500 + (v & 0x7F) * 10);
    }
    return err;
}

uint16_t bq25180_ichg_code_to_ma(uint8_t code)
{
    code &= ICHG_CODE_MASK;
    return (code <= 30) ? (uint16_t)(code + 5) : (uint16_t)(40 + (code - 31) * 10);
}

uint8_t bq25180_ichg_ma_to_code(uint16_t ma)
{
    if (ma <= 5) {
        return 0;
    }
    if (ma <= 35) {
        return (uint8_t)(ma - 5);
    }
    if (ma < 40) {
        return (ma < 38) ? 30 : 31;             /* nearest of 35 and 40 mA */
    }
    if (ma >= 1000) {
        return 127;
    }
    return (uint8_t)(31 + (ma - 40 + 5) / 10);
}

int32_t bq25180_set_charge_current_ma(bq25180_s *d, uint16_t ma)
{
    if (ma < 5 || ma > 1000) {
        return -EINVAL;
    }
    return update(d, BQ25180_REG_ICHG_CTRL, ICHG_CODE_MASK, bq25180_ichg_ma_to_code(ma));
}

int32_t bq25180_get_charge_current_ma(bq25180_s *d, uint16_t *ma)
{
    uint8_t v;
    int32_t err = rd(d, BQ25180_REG_ICHG_CTRL, &v);
    if (err == 0) {
        *ma = bq25180_ichg_code_to_ma(v);
    }
    return err;
}

int32_t bq25180_set_termination(bq25180_s *d, bq25180_termination_t term)
{
    return update(d, BQ25180_REG_CHARGECTRL0, CC0_ITERM_MASK, (uint8_t)((term & 3) << CC0_ITERM_SHIFT));
}

int32_t bq25180_set_precharge_equals_termination(bq25180_s *d, bool equal)
{
    return update(d, BQ25180_REG_CHARGECTRL0, CC0_IPRECHG, equal ? CC0_IPRECHG : 0);
}

int32_t bq25180_set_precharge_threshold_mv(bq25180_s *d, uint16_t mv)
{
    if (mv != 3000 && mv != 2800) {
        return -EINVAL;
    }
    return update(d, BQ25180_REG_IC_CTRL, IC_VLOWV_2800, (mv == 2800) ? IC_VLOWV_2800 : 0);
}

int32_t bq25180_set_recharge_threshold_mv(bq25180_s *d, uint16_t mv)
{
    if (mv != 100 && mv != 200) {
        return -EINVAL;
    }
    return update(d, BQ25180_REG_IC_CTRL, IC_VRCH_200, (mv == 200) ? IC_VRCH_200 : 0);
}

int32_t bq25180_set_safety_timer(bq25180_s *d, bq25180_safety_timer_t t, bool slow_outside_cc_cv)
{
    uint8_t v = (uint8_t)(((t & 3) << IC_SAFETY_SHIFT) | (slow_outside_cc_cv ? IC_2XTMR_EN : 0));
    return update(d, BQ25180_REG_IC_CTRL, IC_SAFETY_MASK | IC_2XTMR_EN, v);
}

/* --- Input --- */

static const uint16_t ilim_ma[8] = { 50, 100, 200, 300, 400, 500, 700, 1100 };

int32_t bq25180_set_input_current_limit_ma(bq25180_s *d, uint16_t ma)
{
    if (ma < 50) {
        return -EINVAL;
    }
    uint8_t code = 0;
    for (uint8_t i = 0; i < 8; i++) {
        if (ilim_ma[i] <= ma) {
            code = i;                           /* highest setting not above ma */
        }
    }
    return update(d, BQ25180_REG_TMR_ILIM, TI_ILIM_MASK, code);
}

int32_t bq25180_get_input_current_limit_ma(bq25180_s *d, uint16_t *ma)
{
    uint8_t v;
    int32_t err = rd(d, BQ25180_REG_TMR_ILIM, &v);
    if (err == 0) {
        *ma = ilim_ma[v & TI_ILIM_MASK];
    }
    return err;
}

int32_t bq25180_set_vindpm(bq25180_s *d, bq25180_vindpm_t v)
{
    return update(d, BQ25180_REG_CHARGECTRL0, CC0_VINDPM_MASK, (uint8_t)((v & 3) << CC0_VINDPM_SHIFT));
}

int32_t bq25180_set_vdppm(bq25180_s *d, bool enable)
{
    return update(d, BQ25180_REG_SYS_REG, SYS_VDPPM_DIS, enable ? 0 : SYS_VDPPM_DIS);
}

/* --- Protection --- */

int32_t bq25180_set_battery_ocp(bq25180_s *d, bq25180_battery_ocp_t ocp)
{
    return update(d, BQ25180_REG_CHARGECTRL1, CC1_IBAT_OCP_MASK, (uint8_t)((ocp & 3) << CC1_IBAT_OCP_SHIFT));
}

int32_t bq25180_set_battery_uvlo_mv(bq25180_s *d, uint16_t mv)
{
    /* 010 = 3.0 V (000 and 001 are also 3.0 V), then 200 mV steps down */
    if (mv < 2000 || mv > 3000) {
        return -EINVAL;
    }
    uint8_t code = (uint8_t)(2 + (3000 - mv + 100) / 200);
    return update(d, BQ25180_REG_CHARGECTRL1, CC1_BUVLO_MASK, (uint8_t)(code << CC1_BUVLO_SHIFT));
}

int32_t bq25180_set_thermal_regulation(bq25180_s *d, bool enable)
{
    return update(d, BQ25180_REG_CHARGECTRL0, CC0_THERM_REG_MASK, enable ? CC0_THERM_REG_100C : CC0_THERM_REG_OFF);
}

int32_t bq25180_set_watchdog(bq25180_s *d, bq25180_watchdog_t wd)
{
    return update(d, BQ25180_REG_IC_CTRL, IC_WATCHDOG_MASK, (uint8_t)(wd & 3));
}

int32_t bq25180_set_watchdog_15s_after_plug(bq25180_s *d, bool enable)
{
    return update(d, BQ25180_REG_SYS_REG, SYS_WATCHDOG_15S, enable ? SYS_WATCHDOG_15S : 0);
}

/* --- TS --- */

int32_t bq25180_set_ts_charge_control(bq25180_s *d, bool enable)
{
    return update(d, BQ25180_REG_IC_CTRL, IC_TS_EN, enable ? IC_TS_EN : 0);
}

int32_t bq25180_set_ts_thresholds(bq25180_s *d, int8_t hot_c, int8_t cold_c, bool warm_zone, bool cool_zone,
                                  bool reduced_current_fifth, bool reduced_voltage_200mv)
{
    uint8_t hot, cold;
    switch (hot_c) {
    case 60: hot = 0; break;
    case 65: hot = 1; break;
    case 50: hot = 2; break;
    case 45: hot = 3; break;
    default: return -EINVAL;
    }
    switch (cold_c) {
    case 0:  cold = 0; break;
    case 3:  cold = 1; break;
    case 5:  cold = 2; break;
    case -3: cold = 3; break;
    default: return -EINVAL;
    }
    uint8_t v = (uint8_t)((hot << TS_HOT_SHIFT) | (cold << TS_COLD_SHIFT) |
                          (warm_zone ? 0 : TS_WARM_DIS) | (cool_zone ? 0 : TS_COOL_DIS) |
                          (reduced_current_fifth ? TS_ICHG_FIFTH : 0) | (reduced_voltage_200mv ? TS_VRCG_200 : 0));
    return wr(d, BQ25180_REG_TS_CONTROL, v);
}

/* --- SYS --- */

int32_t bq25180_set_sys_voltage_mv(bq25180_s *d, uint16_t mv)
{
    uint8_t code;
    if (mv == BQ25180_SYS_TRACK_BATTERY) {
        code = 0;
    } else if (mv == BQ25180_SYS_PASS_THROUGH) {
        code = 7;
    } else if (mv >= 4400 && mv <= 4900) {
        code = (uint8_t)(1 + (mv - 4400 + 50) / 100);
    } else {
        return -EINVAL;
    }
    return update(d, BQ25180_REG_SYS_REG, SYS_CTRL_MASK, (uint8_t)(code << SYS_CTRL_SHIFT));
}

int32_t bq25180_set_sys_mode(bq25180_s *d, bq25180_sys_mode_t mode)
{
    return update(d, BQ25180_REG_SYS_REG, SYS_MODE_MASK, (uint8_t)((mode & 3) << SYS_MODE_SHIFT));
}

/* --- Interrupts --- */

int32_t bq25180_set_interrupts(bq25180_s *d, uint8_t en)
{
    uint8_t cc1 = (uint8_t)(((en & BQ25180_INT_CHARGE_STATUS) ? 0 : CC1_CHG_STATUS_MASK) |
                            ((en & BQ25180_INT_INPUT_LIMIT) ? 0 : CC1_ILIM_MASK) |
                            ((en & BQ25180_INT_DPM) ? 0 : CC1_VDPM_MASK));
    int32_t err = update(d, BQ25180_REG_CHARGECTRL1, CC1_CHG_STATUS_MASK | CC1_ILIM_MASK | CC1_VDPM_MASK, cc1);
    if (err != 0) {
        return err;
    }
    uint8_t mid = (uint8_t)(((en & BQ25180_INT_TS) ? 0 : MID_TS_MASK) |
                            ((en & BQ25180_INT_THERMAL_REG) ? 0 : MID_TREG_MASK) |
                            ((en & BQ25180_INT_BATTERY) ? 0 : MID_BAT_MASK) |
                            ((en & BQ25180_INT_POWER_GOOD) ? 0 : MID_PG_MASK));
    return update(d, BQ25180_REG_MASK_ID, MID_TS_MASK | MID_TREG_MASK | MID_BAT_MASK | MID_PG_MASK, mid);
}

/* --- Pushbutton --- */

int32_t bq25180_set_button(bq25180_s *d, bool enable, uint16_t wake1_ms, uint16_t wake2_ms,
                           uint8_t long_press_s, bq25180_long_press_action_t action, bool needs_input)
{
    if ((wake1_ms != 300 && wake1_ms != 1000) || (wake2_ms != 2000 && wake2_ms != 3000) ||
        (long_press_s != 5 && long_press_s != 10 && long_press_s != 15 && long_press_s != 20)) {
        return -EINVAL;
    }
    uint8_t sr = (uint8_t)(((action & 3) << SR_PB_LPRESS_SHIFT) | ((wake1_ms == 1000) ? SR_WAKE1_1S : 0) |
                           ((wake2_ms == 3000) ? SR_WAKE2_3S : 0) | (enable ? SR_EN_PUSH : 0));
    /* Never write the REG_RST or EN_RST_SHIP bits from here */
    int32_t err = update(d, BQ25180_REG_SHIP_RST, SR_PB_LPRESS_MASK | SR_WAKE1_1S | SR_WAKE2_3S | SR_EN_PUSH, sr);
    if (err != 0) {
        return err;
    }
    uint8_t ti = (uint8_t)((((long_press_s / 5) - 1) << TI_MR_LPRESS_SHIFT) | (needs_input ? TI_MR_RESET_VIN : 0));
    return update(d, BQ25180_REG_TMR_ILIM, TI_MR_LPRESS_MASK | TI_MR_RESET_VIN, ti);
}

int32_t bq25180_set_autowake_ms(bq25180_s *d, uint16_t ms)
{
    uint8_t code;
    switch (ms) {
    case 500:  code = 0; break;
    case 1000: code = 1; break;
    case 2000: code = 2; break;
    case 4000: code = 3; break;
    default:   return -EINVAL;
    }
    return update(d, BQ25180_REG_TMR_ILIM, TI_AUTOWAKE_MASK, (uint8_t)(code << TI_AUTOWAKE_SHIFT));
}

/* --- Power states --- */

static int32_t ship_rst(bq25180_s *d, uint8_t bits)
{
    return update(d, BQ25180_REG_SHIP_RST, SR_REG_RST | SR_EN_RST_SHIP_MASK, bits);
}

int32_t bq25180_enter_ship_mode(bq25180_s *d)   { return ship_rst(d, SR_SHIP); }
int32_t bq25180_enter_shutdown(bq25180_s *d)    { return ship_rst(d, SR_SHUTDOWN); }
int32_t bq25180_hardware_reset(bq25180_s *d)    { return ship_rst(d, SR_HW_RESET); }
int32_t bq25180_register_reset(bq25180_s *d)    { return ship_rst(d, SR_REG_RST); }

/* --- Raw --- */

int32_t bq25180_read_reg(bq25180_s *d, uint8_t reg, uint8_t *val)
{
    return (reg < BQ25180_REG_COUNT) ? rd(d, reg, val) : -EINVAL;
}

int32_t bq25180_write_reg(bq25180_s *d, uint8_t reg, uint8_t val)
{
    return (reg < BQ25180_REG_COUNT) ? wr(d, reg, val) : -EINVAL;
}

int32_t bq25180_read_all(bq25180_s *d, uint8_t regs[BQ25180_REG_COUNT])
{
    return hal_i2c_read_regs(d->bus, BQ25180_ADDR, 0x00, regs, BQ25180_REG_COUNT);
}
