/*
 * hal_accel.h
 *
 * Accelerometer interface: what the app needs from any wake-on-motion
 * part (ADXL362 now, an I2C part like the LIS2DW12 later). Each driver
 * embeds a hal_accel_s as its first member and fills it in at init.
 *
 * Notes:
 * - Units are mg. Drivers convert from their own range and resolution.
 * - Task context only; calls can block for a sample or a settle delay.
 * - Returns 0, or a negative errno: -EINVAL, -ENOSYS if the part can't do
 *   it, -EIO, -ETIMEDOUT.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#ifndef HAL_ACCEL_H
#define HAL_ACCEL_H

#include <errno.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct hal_accel_s hal_accel_s;

typedef struct {
    int16_t x_mg;
    int16_t y_mg;
    int16_t z_mg;
} hal_accel_sample_s;

/* Measurement on. Samples are not valid until this is called. */
static inline int32_t hal_accel_start(hal_accel_s *acc);

/* Lowest-power standby. Also disarms motion wake. */
static inline int32_t hal_accel_stop(hal_accel_s *acc);

/* Wait for a new sample and read it. Needs hal_accel_start() first. */
static inline int32_t hal_accel_read(hal_accel_s *acc, hal_accel_sample_s *s);

/* Watch for motion of more than thresh_mg from the current resting
 * position, in the part's lowest-power mode, and latch the wake
 * interrupt pin when it happens. May block while the part settles. */
static inline int32_t hal_accel_arm_wake(hal_accel_s *acc, uint16_t thresh_mg);

/* Read and clear the latched wake. *motion is true if motion was seen
 * since the last call. */
static inline int32_t hal_accel_ack_wake(hal_accel_s *acc, bool *motion);

/* ---------------------------------------------------------------------
 * Internal: filled in by the driver. Callers use the functions above.
 * --------------------------------------------------------------------- */

struct hal_accel_s {
    int32_t (*start)(hal_accel_s *acc);
    int32_t (*stop)(hal_accel_s *acc);
    int32_t (*read)(hal_accel_s *acc, hal_accel_sample_s *s);
    int32_t (*arm_wake)(hal_accel_s *acc, uint16_t thresh_mg);
    int32_t (*ack_wake)(hal_accel_s *acc, bool *motion);
};

static inline int32_t hal_accel_start(hal_accel_s *acc)
{
    if (acc == NULL) {
        return -EINVAL;
    }
    if (acc->start == NULL) {
        return -ENOSYS;
    }
    return acc->start(acc);
}

static inline int32_t hal_accel_stop(hal_accel_s *acc)
{
    if (acc == NULL) {
        return -EINVAL;
    }
    if (acc->stop == NULL) {
        return -ENOSYS;
    }
    return acc->stop(acc);
}

static inline int32_t hal_accel_read(hal_accel_s *acc, hal_accel_sample_s *s)
{
    if (acc == NULL || s == NULL) {
        return -EINVAL;
    }
    if (acc->read == NULL) {
        return -ENOSYS;
    }
    return acc->read(acc, s);
}

static inline int32_t hal_accel_arm_wake(hal_accel_s *acc, uint16_t thresh_mg)
{
    if (acc == NULL) {
        return -EINVAL;
    }
    if (acc->arm_wake == NULL) {
        return -ENOSYS;
    }
    return acc->arm_wake(acc, thresh_mg);
}

static inline int32_t hal_accel_ack_wake(hal_accel_s *acc, bool *motion)
{
    if (acc == NULL || motion == NULL) {
        return -EINVAL;
    }
    if (acc->ack_wake == NULL) {
        return -ENOSYS;
    }
    return acc->ack_wake(acc, motion);
}

#ifdef __cplusplus
}
#endif

#endif /* HAL_ACCEL_H */
