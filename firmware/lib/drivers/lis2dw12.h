/*
 * lis2dw12.h
 *
 * Driver for the ST LIS2DW12 accelerometer over I2C, behind hal_accel_s.
 * Portable: talks only through hal_i2c_s and hal_time.
 *
 * Usage:
 *     static lis2dw12_s acc;
 *     lis2dw12_init(&acc, i2c, LIS2DW12_ADDR_SA0_HIGH);
 *     hal_accel_s *a = lis2dw12_accel(&acc);
 *     hal_accel_start(a); hal_accel_read(a, &s);
 *     hal_accel_arm_wake(a, 150);   // then deep sleep, INT1 wakes
 *
 * Notes:
 * - Measuring: 50 Hz, high-performance, +/-4 g, 0.488 mg/LSB (14-bit).
 * - Wake: 12.5 Hz low-power mode 1, +/-2 g, wake-up threshold in steps of
 *   31.25 mg (FS/64) on high-pass filtered data, so it fires on a change
 *   from rest whatever the orientation. INT1 is push-pull, active high,
 *   latched until ack_wake() reads WAKE_UP_SRC.
 * - Returns 0 or a negative errno. -ENODEV: WHO_AM_I didn't match.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#ifndef LIS2DW12_H
#define LIS2DW12_H

#include <stdint.h>
#include "hal_accel.h"
#include "hal_i2c.h"

#ifdef __cplusplus
extern "C" {
#endif

#define LIS2DW12_ADDR_SA0_LOW   0x18
#define LIS2DW12_ADDR_SA0_HIGH  0x19
#define LIS2DW12_WHO_AM_I_VAL   0x44

typedef struct lis2dw12_s lis2dw12_s;

/* Check WHO_AM_I, soft reset, set block data update and auto-increment.
 * Leaves the part powered down. */
int32_t lis2dw12_init(lis2dw12_s *dev, hal_i2c_s *bus, uint8_t addr);

hal_accel_s *lis2dw12_accel(lis2dw12_s *dev);

/* Built-in self-test: fills the per-axis deflection in mg. The datasheet
 * passes 70 to 1500 mg on each axis. Leaves the part measuring. */
int32_t lis2dw12_self_test(lis2dw12_s *dev, int16_t delta_mg[3]);

/* Raw register access, for the CLI */
int32_t lis2dw12_read_reg(lis2dw12_s *dev, uint8_t reg, uint8_t *val);

/* ---------------------------------------------------------------------
 * Internal: allocate one, but don't touch the fields.
 * --------------------------------------------------------------------- */

struct lis2dw12_s {
    hal_accel_s hal;        /* first, so a hal_accel_s * is a lis2dw12_s * */
    hal_i2c_s  *bus;
    uint8_t     addr;
};

#ifdef __cplusplus
}
#endif

#endif /* LIS2DW12_H */
