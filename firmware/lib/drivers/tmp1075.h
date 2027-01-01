/*
 * tmp1075.h
 *
 * Driver for the TI TMP1075 digital temperature sensor over I2C.
 * Portable: talks only through hal_i2c_s and hal_time.
 *
 * Usage:
 *     static tmp1075_s ts;
 *     tmp1075_init(&ts, i2c, TMP1075_ADDR_GND);
 *     int32_t mc;
 *     tmp1075_read_mc(&ts, &mc);               // millidegrees C
 *
 * Notes:
 * - 12-bit, 0.0625 C per LSB, +/-0.25 C typical. Registers are 16 bits,
 *   MSB first, temperatures left-justified.
 * - Continuous conversion at 27.5 to 220 ms, or shut down with one-shot
 *   conversions (tmp1075_one_shot_mc), which saves power between reads.
 * - ALERT (open drain) follows the limits: comparator mode asserts above
 *   the high limit and releases below the low limit; interrupt mode
 *   asserts on either crossing and releases on any register read.
 * - Returns 0 or a negative errno. -ENODEV: the device ID wasn't 0x7500.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#ifndef TMP1075_H
#define TMP1075_H

#include <stdbool.h>
#include <stdint.h>
#include "hal_i2c.h"

#ifdef __cplusplus
extern "C" {
#endif

#define TMP1075_ADDR_GND        0x48    /* A2..A0 low */

#define TMP1075_REG_TEMP        0x00
#define TMP1075_REG_CONFIG      0x01
#define TMP1075_REG_LOW_LIMIT   0x02
#define TMP1075_REG_HIGH_LIMIT  0x03
#define TMP1075_REG_DEVICE_ID   0x0F
#define TMP1075_DEVICE_ID       0x7500

typedef enum {
    TMP1075_RATE_27_5MS = 0, TMP1075_RATE_55MS, TMP1075_RATE_110MS, TMP1075_RATE_220MS,
} tmp1075_rate_t;

typedef enum {
    TMP1075_ALERT_COMPARATOR = 0,       /* above high, until below low */
    TMP1075_ALERT_INTERRUPT,            /* each crossing, until a register read */
} tmp1075_alert_mode_t;

typedef struct tmp1075_s tmp1075_s;

/* Check the device ID. Changes nothing on the part. */
int32_t tmp1075_init(tmp1075_s *dev, hal_i2c_s *bus, uint8_t addr);

/* Last conversion, in millidegrees C */
int32_t tmp1075_read_mc(tmp1075_s *dev, int32_t *mc);

/* Continuous conversions at rate, or shut down (about 0.5 uA) */
int32_t tmp1075_set_continuous(tmp1075_s *dev, tmp1075_rate_t rate);
int32_t tmp1075_shutdown(tmp1075_s *dev);

/* One conversion from shutdown: starts it, waits, reads. Leaves the part
 * shut down. */
int32_t tmp1075_one_shot_mc(tmp1075_s *dev, int32_t *mc);

/* Limits in millidegrees C, rounded to 0.0625 C */
int32_t tmp1075_set_limits(tmp1075_s *dev, int32_t low_mc, int32_t high_mc);
int32_t tmp1075_get_limits(tmp1075_s *dev, int32_t *low_mc, int32_t *high_mc);

/* ALERT behavior: mode, active high or low, and how many conversions in
 * a row (1, 2, 4 or 6) must be past a limit */
int32_t tmp1075_set_alert(tmp1075_s *dev, tmp1075_alert_mode_t mode, bool active_high, uint8_t faults);

/* Raw access, for the CLI */
int32_t tmp1075_read_reg(tmp1075_s *dev, uint8_t reg, uint16_t *val);
int32_t tmp1075_write_reg(tmp1075_s *dev, uint8_t reg, uint16_t val);

/* Conversions, exposed for tests */
int32_t  tmp1075_raw_to_mc(uint16_t raw);
uint16_t tmp1075_mc_to_raw(int32_t mc);

/* ---------------------------------------------------------------------
 * Internal: allocate one, but don't touch the fields.
 * --------------------------------------------------------------------- */

struct tmp1075_s {
    hal_i2c_s *bus;
    uint8_t    addr;
};

#ifdef __cplusplus
}
#endif

#endif /* TMP1075_H */
