/*
 * bq25180.h
 *
 * Driver for the TI BQ25180 1-cell linear charger with power path and a
 * pushbutton controller, over I2C. Portable: talks only through
 * hal_i2c_s. Register map from the datasheet (SLUSE99), section 8.5.
 *
 * Usage:
 *     static bq25180_s chg;
 *     bq25180_init(&chg, i2c);                  // checks the device ID
 *     bq25180_set_watchdog(&chg, BQ25180_WATCHDOG_OFF);
 *     bq25180_set_charge_current_ma(&chg, 300);
 *     bq25180_status_s st;
 *     bq25180_read_status(&chg, &st);
 *
 * Notes:
 * - Left at its default, the I2C watchdog resets every register after
 *   160 s without an access. Turn it off (or keep talking to the part).
 * - STAT1's wake and safety-timer flags and all of FLAG0 clear on read.
 *   bq25180_read_status() and bq25180_read_flags() consume them.
 * - The pushbutton (the TS/MR pin) is timed by the part: a short press
 *   sets WAKE1 (0.3 or 1 s), a longer one WAKE2 (2 or 3 s), and a long
 *   press (5 to 20 s) does the long-press action (default: ship mode).
 * - Every setter rounds to the nearest setting the part supports and
 *   leaves the other bits of the register alone.
 * - Returns 0 or a negative errno. -ENODEV: the device ID didn't match.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#ifndef BQ25180_H
#define BQ25180_H

#include <stdbool.h>
#include <stdint.h>
#include "hal_i2c.h"

#ifdef __cplusplus
extern "C" {
#endif

#define BQ25180_ADDR            0x6A

/* Registers */
#define BQ25180_REG_STAT0       0x00
#define BQ25180_REG_STAT1       0x01
#define BQ25180_REG_FLAG0       0x02
#define BQ25180_REG_VBAT_CTRL   0x03
#define BQ25180_REG_ICHG_CTRL   0x04
#define BQ25180_REG_CHARGECTRL0 0x05
#define BQ25180_REG_CHARGECTRL1 0x06
#define BQ25180_REG_IC_CTRL     0x07
#define BQ25180_REG_TMR_ILIM    0x08
#define BQ25180_REG_SHIP_RST    0x09
#define BQ25180_REG_SYS_REG     0x0A
#define BQ25180_REG_TS_CONTROL  0x0B
#define BQ25180_REG_MASK_ID     0x0C
#define BQ25180_REG_COUNT       0x0D

#define BQ25180_DEVICE_ID       0x0     /* MASK_ID bits 3:0 */

typedef enum {
    BQ25180_CHARGE_NOT_CHARGING = 0,    /* enabled but not charging */
    BQ25180_CHARGE_CONSTANT_CURRENT,    /* trickle, precharge or fast charge */
    BQ25180_CHARGE_CONSTANT_VOLTAGE,
    BQ25180_CHARGE_DONE,                /* done, or disabled by the host */
} bq25180_charge_state_t;

typedef enum {
    BQ25180_TS_NORMAL = 0,
    BQ25180_TS_SUSPENDED,               /* too hot or cold: charging suspended */
    BQ25180_TS_COOL,                    /* cool or cold zone: current reduced */
    BQ25180_TS_WARM,                    /* warm or hot zone: voltage reduced */
} bq25180_ts_zone_t;

typedef struct {
    /* STAT0 */
    bool                   ts_open;
    bq25180_charge_state_t charge;
    bool                   input_limit_active;
    bool                   vdppm_active;
    bool                   vindpm_active;
    bool                   thermal_regulation;
    bool                   input_good;
    /* STAT1 */
    bool                   input_overvoltage;
    bool                   battery_uvlo;
    bq25180_ts_zone_t      ts_zone;
    bool                   safety_timer_fault;  /* clears on read */
    bool                   wake1;               /* short press, clears on read */
    bool                   wake2;               /* longer press, clears on read */
} bq25180_status_s;

/* FLAG0: each is "happened since the last read"; reading clears them */
typedef struct {
    bool ts_fault;
    bool input_limit;
    bool vdppm;
    bool vindpm;
    bool thermal_regulation;
    bool input_overvoltage;
    bool battery_uvlo;
    bool battery_overcurrent;
} bq25180_flags_s;

typedef enum {
    BQ25180_TERM_OFF = 0, BQ25180_TERM_5_PERCENT, BQ25180_TERM_10_PERCENT, BQ25180_TERM_20_PERCENT,
} bq25180_termination_t;

typedef enum {
    BQ25180_VINDPM_4200MV = 0, BQ25180_VINDPM_4500MV, BQ25180_VINDPM_4700MV, BQ25180_VINDPM_OFF,
} bq25180_vindpm_t;

typedef enum {
    BQ25180_BAT_OCP_500MA = 0, BQ25180_BAT_OCP_1000MA, BQ25180_BAT_OCP_1500MA, BQ25180_BAT_OCP_OFF,
} bq25180_battery_ocp_t;

typedef enum {
    BQ25180_SAFETY_TIMER_3H = 0, BQ25180_SAFETY_TIMER_6H, BQ25180_SAFETY_TIMER_12H, BQ25180_SAFETY_TIMER_OFF,
} bq25180_safety_timer_t;

typedef enum {
    BQ25180_WATCHDOG_160S_DEFAULTS = 0,  /* reset registers to defaults */
    BQ25180_WATCHDOG_160S_HW_RESET,
    BQ25180_WATCHDOG_40S_HW_RESET,
    BQ25180_WATCHDOG_OFF,
} bq25180_watchdog_t;

typedef enum {
    BQ25180_LONG_PRESS_NONE = 0,
    BQ25180_LONG_PRESS_HW_RESET,        /* power-cycle SYS */
    BQ25180_LONG_PRESS_SHIP,            /* ship mode: button or adapter wakes */
    BQ25180_LONG_PRESS_SHUTDOWN,        /* shutdown: only an adapter wakes */
} bq25180_long_press_action_t;

typedef enum {
    BQ25180_SYS_FROM_INPUT_OR_BATTERY = 0,  /* normal power path */
    BQ25180_SYS_FROM_BATTERY,               /* battery only, even on USB */
    BQ25180_SYS_OFF_FLOATING,
    BQ25180_SYS_OFF_PULLDOWN,
} bq25180_sys_mode_t;

/* SYS regulation: 0 = battery tracking, 4400 to 4900 mV, or pass-through */
#define BQ25180_SYS_TRACK_BATTERY   0
#define BQ25180_SYS_PASS_THROUGH    0xFFFF

/* Interrupt sources. Set bits are unmasked (they pull ~INT low). */
#define BQ25180_INT_CHARGE_STATUS   0x01    /* any charge state change */
#define BQ25180_INT_INPUT_LIMIT     0x02
#define BQ25180_INT_DPM             0x04    /* VINDPM and VDPPM */
#define BQ25180_INT_TS              0x08
#define BQ25180_INT_THERMAL_REG     0x10
#define BQ25180_INT_BATTERY         0x20    /* battery overcurrent and UVLO */
#define BQ25180_INT_POWER_GOOD      0x40    /* input good and input overvoltage */
#define BQ25180_INT_DEFAULT         (BQ25180_INT_DPM | BQ25180_INT_BATTERY | BQ25180_INT_POWER_GOOD)

typedef struct bq25180_s bq25180_s;

/* Check the device ID. Changes nothing on the part. */
int32_t bq25180_init(bq25180_s *dev, hal_i2c_s *bus);

/* Status and flags (see the notes: some bits clear on read) */
int32_t bq25180_read_status(bq25180_s *dev, bq25180_status_s *st);
int32_t bq25180_read_flags(bq25180_s *dev, bq25180_flags_s *fl);

/* Charging */
int32_t bq25180_set_charging(bq25180_s *dev, bool enable);
int32_t bq25180_set_charge_voltage_mv(bq25180_s *dev, uint16_t mv);    /* 3500 to 4650, 10 mV steps */
int32_t bq25180_get_charge_voltage_mv(bq25180_s *dev, uint16_t *mv);
int32_t bq25180_set_charge_current_ma(bq25180_s *dev, uint16_t ma);    /* 5 to 1000 */
int32_t bq25180_get_charge_current_ma(bq25180_s *dev, uint16_t *ma);
int32_t bq25180_set_termination(bq25180_s *dev, bq25180_termination_t term);
int32_t bq25180_set_precharge_equals_termination(bq25180_s *dev, bool equal);  /* false: 2x */
int32_t bq25180_set_precharge_threshold_mv(bq25180_s *dev, uint16_t mv);       /* 3000 or 2800 */
int32_t bq25180_set_recharge_threshold_mv(bq25180_s *dev, uint16_t mv);        /* 100 or 200 below VBATREG */
int32_t bq25180_set_safety_timer(bq25180_s *dev, bq25180_safety_timer_t t, bool slow_outside_cc_cv);

/* Input */
int32_t bq25180_set_input_current_limit_ma(bq25180_s *dev, uint16_t ma);  /* 50 to 1100, rounds down */
int32_t bq25180_get_input_current_limit_ma(bq25180_s *dev, uint16_t *ma);
int32_t bq25180_set_vindpm(bq25180_s *dev, bq25180_vindpm_t v);
int32_t bq25180_set_vdppm(bq25180_s *dev, bool enable);

/* Protection */
int32_t bq25180_set_battery_ocp(bq25180_s *dev, bq25180_battery_ocp_t ocp);
int32_t bq25180_set_battery_uvlo_mv(bq25180_s *dev, uint16_t mv);       /* 2000 to 3000, 200 mV steps */
int32_t bq25180_set_thermal_regulation(bq25180_s *dev, bool enable);    /* 100 C */
int32_t bq25180_set_watchdog(bq25180_s *dev, bq25180_watchdog_t wd);
int32_t bq25180_set_watchdog_15s_after_plug(bq25180_s *dev, bool enable);

/* Thermistor (TS) */
int32_t bq25180_set_ts_charge_control(bq25180_s *dev, bool enable);
/* hot_c: 45, 50, 60, 65. cold_c: -3, 0, 3, 5. warm/cool zones on or off.
 * reduced_current_fifth: cool zone charges at 0.2x ICHG instead of 0.5x.
 * reduced_voltage_200mv: warm zone lowers VBATREG by 200 mV instead of 100. */
int32_t bq25180_set_ts_thresholds(bq25180_s *dev, int8_t hot_c, int8_t cold_c, bool warm_zone, bool cool_zone,
                                  bool reduced_current_fifth, bool reduced_voltage_200mv);

/* SYS output */
int32_t bq25180_set_sys_voltage_mv(bq25180_s *dev, uint16_t mv);        /* see BQ25180_SYS_* */
int32_t bq25180_set_sys_mode(bq25180_s *dev, bq25180_sys_mode_t mode);

/* Interrupts: a set of BQ25180_INT_* to unmask; the rest are masked */
int32_t bq25180_set_interrupts(bq25180_s *dev, uint8_t enabled);

/* Pushbutton. wake1_ms 300 or 1000; wake2_ms 2000 or 3000; long_press_s 5,
 * 10, 15 or 20. needs_input: the long-press action also needs USB power. */
int32_t bq25180_set_button(bq25180_s *dev, bool enable, uint16_t wake1_ms, uint16_t wake2_ms,
                           uint8_t long_press_s, bq25180_long_press_action_t action, bool needs_input);
/* Delay before the part restarts SYS after a hardware reset: 500, 1000,
 * 2000 or 4000 ms */
int32_t bq25180_set_autowake_ms(bq25180_s *dev, uint16_t ms);

/* Power states. Ship mode: about 3 uA, the button or USB wakes it.
 * Shutdown: lower still, only USB wakes it. Hardware reset power-cycles
 * SYS (the whole board). Register reset restores every default. */
int32_t bq25180_enter_ship_mode(bq25180_s *dev);
int32_t bq25180_enter_shutdown(bq25180_s *dev);
int32_t bq25180_hardware_reset(bq25180_s *dev);
int32_t bq25180_register_reset(bq25180_s *dev);

/* Raw access, for the CLI */
int32_t bq25180_read_reg(bq25180_s *dev, uint8_t reg, uint8_t *val);
int32_t bq25180_write_reg(bq25180_s *dev, uint8_t reg, uint8_t val);
int32_t bq25180_read_all(bq25180_s *dev, uint8_t regs[BQ25180_REG_COUNT]);

/* Helpers, exposed for tests */
uint16_t bq25180_ichg_code_to_ma(uint8_t code);
uint8_t  bq25180_ichg_ma_to_code(uint16_t ma);

/* ---------------------------------------------------------------------
 * Internal: allocate one, but don't touch the fields.
 * --------------------------------------------------------------------- */

struct bq25180_s {
    hal_i2c_s *bus;
};

#ifdef __cplusplus
}
#endif

#endif /* BQ25180_H */
