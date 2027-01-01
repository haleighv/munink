/*
 * hal_i2c.h
 *
 * I2C bus interface for the portable drivers: one call that writes some
 * bytes to a 7-bit address, then optionally reads some back (repeated
 * start). Enough for register-style parts (LIS2DW12, MAX17048, ...).
 *
 * Notes:
 * - Returns 0, or a negative errno: -EINVAL, -EIO (NAK, bus error),
 *   -ETIMEDOUT.
 * - Task context only.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#ifndef HAL_I2C_H
#define HAL_I2C_H

#include <errno.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct hal_i2c_s hal_i2c_s;

struct hal_i2c_s {
    int32_t (*write_read)(hal_i2c_s *bus, uint8_t addr, const uint8_t *w, size_t wn,
                          uint8_t *r, size_t rn);
};

/* Write wn bytes to addr, then read rn bytes (rn may be 0) */
static inline int32_t hal_i2c_write_read(hal_i2c_s *bus, uint8_t addr, const uint8_t *w, size_t wn,
                                         uint8_t *r, size_t rn)
{
    if (bus == NULL || bus->write_read == NULL || (wn > 0 && w == NULL) || (rn > 0 && r == NULL)) {
        return -EINVAL;
    }
    return bus->write_read(bus, addr, w, wn, r, rn);
}

/* 8-bit register helpers */
static inline int32_t hal_i2c_read_regs(hal_i2c_s *bus, uint8_t addr, uint8_t reg, uint8_t *buf, size_t n)
{
    return hal_i2c_write_read(bus, addr, &reg, 1, buf, n);
}

static inline int32_t hal_i2c_write_reg(hal_i2c_s *bus, uint8_t addr, uint8_t reg, uint8_t val)
{
    uint8_t b[2] = { reg, val };
    return hal_i2c_write_read(bus, addr, b, 2, NULL, 0);
}

#ifdef __cplusplus
}
#endif

#endif /* HAL_I2C_H */
