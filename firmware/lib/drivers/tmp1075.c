/*
 * tmp1075.c
 *
 * See tmp1075.h. Register map from the TMP1075 datasheet (SBOS854).
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#include "tmp1075.h"
#include "hal_time.h"

/* Configuration register, upper byte (the lower byte reads 0xFF) */
#define CFG_OS          0x8000      /* one-shot start (from shutdown) */
#define CFG_RATE_SHIFT  13
#define CFG_RATE_MASK   0x6000
#define CFG_FAULT_SHIFT 11
#define CFG_FAULT_MASK  0x1800
#define CFG_POL         0x0400      /* 1: ALERT active high */
#define CFG_TM          0x0200      /* 1: interrupt mode */
#define CFG_SD          0x0100      /* 1: shut down */
#define CFG_LOW_BYTE    0x00FF

#define ONE_SHOT_WAIT_MS 30         /* one conversion takes up to 27.5 ms */

int32_t tmp1075_read_reg(tmp1075_s *d, uint8_t reg, uint16_t *val)
{
    uint8_t b[2];
    int32_t err = hal_i2c_read_regs(d->bus, d->addr, reg, b, 2);
    if (err == 0) {
        *val = (uint16_t)((b[0] << 8) | b[1]);
    }
    return err;
}

int32_t tmp1075_write_reg(tmp1075_s *d, uint8_t reg, uint16_t val)
{
    uint8_t b[3] = { reg, (uint8_t)(val >> 8), (uint8_t)val };
    return hal_i2c_write_read(d->bus, d->addr, b, 3, NULL, 0);
}

static int32_t update_cfg(tmp1075_s *d, uint16_t mask, uint16_t val)
{
    uint16_t v;
    int32_t err = tmp1075_read_reg(d, TMP1075_REG_CONFIG, &v);
    if (err != 0) {
        return err;
    }
    v = (uint16_t)(((v & ~mask) | (val & mask)) | CFG_LOW_BYTE);
    return tmp1075_write_reg(d, TMP1075_REG_CONFIG, v);
}

int32_t tmp1075_raw_to_mc(uint16_t raw)
{
    return ((int32_t)((int16_t)raw >> 4) * 625) / 10;     /* 0.0625 C = 62.5 mC */
}

uint16_t tmp1075_mc_to_raw(int32_t mc)
{
    int32_t lsb = (mc >= 0) ? (mc * 10 + 312) / 625 : (mc * 10 - 312) / 625;
    if (lsb > 2047) {
        lsb = 2047;
    } else if (lsb < -2048) {
        lsb = -2048;
    }
    return (uint16_t)((uint16_t)(int16_t)lsb << 4);
}

int32_t tmp1075_init(tmp1075_s *d, hal_i2c_s *bus, uint8_t addr)
{
    if (d == NULL || bus == NULL) {
        return -EINVAL;
    }
    d->bus = bus;
    d->addr = addr;
    uint16_t id;
    int32_t err = tmp1075_read_reg(d, TMP1075_REG_DEVICE_ID, &id);
    if (err != 0) {
        return err;
    }
    return (id == TMP1075_DEVICE_ID) ? 0 : -ENODEV;
}

int32_t tmp1075_read_mc(tmp1075_s *d, int32_t *mc)
{
    uint16_t raw;
    int32_t err = tmp1075_read_reg(d, TMP1075_REG_TEMP, &raw);
    if (err == 0) {
        *mc = tmp1075_raw_to_mc(raw);
    }
    return err;
}

int32_t tmp1075_set_continuous(tmp1075_s *d, tmp1075_rate_t rate)
{
    return update_cfg(d, CFG_RATE_MASK | CFG_SD | CFG_OS, (uint16_t)((rate & 3) << CFG_RATE_SHIFT));
}

int32_t tmp1075_shutdown(tmp1075_s *d)
{
    return update_cfg(d, CFG_SD | CFG_OS, CFG_SD);
}

int32_t tmp1075_one_shot_mc(tmp1075_s *d, int32_t *mc)
{
    int32_t err = update_cfg(d, CFG_SD | CFG_OS, CFG_SD | CFG_OS);
    if (err != 0) {
        return err;
    }
    hal_delay_ms(ONE_SHOT_WAIT_MS);
    return tmp1075_read_mc(d, mc);
}

int32_t tmp1075_set_limits(tmp1075_s *d, int32_t low_mc, int32_t high_mc)
{
    if (low_mc > high_mc) {
        return -EINVAL;
    }
    int32_t err = tmp1075_write_reg(d, TMP1075_REG_LOW_LIMIT, tmp1075_mc_to_raw(low_mc));
    return (err == 0) ? tmp1075_write_reg(d, TMP1075_REG_HIGH_LIMIT, tmp1075_mc_to_raw(high_mc)) : err;
}

int32_t tmp1075_get_limits(tmp1075_s *d, int32_t *low_mc, int32_t *high_mc)
{
    uint16_t lo, hi;
    int32_t err = tmp1075_read_reg(d, TMP1075_REG_LOW_LIMIT, &lo);
    if (err == 0) {
        err = tmp1075_read_reg(d, TMP1075_REG_HIGH_LIMIT, &hi);
    }
    if (err == 0) {
        *low_mc = tmp1075_raw_to_mc(lo);
        *high_mc = tmp1075_raw_to_mc(hi);
    }
    return err;
}

int32_t tmp1075_set_alert(tmp1075_s *d, tmp1075_alert_mode_t mode, bool active_high, uint8_t faults)
{
    uint16_t f;
    switch (faults) {
    case 1: f = 0; break;
    case 2: f = 1; break;
    case 4: f = 2; break;
    case 6: f = 3; break;
    default: return -EINVAL;
    }
    uint16_t v = (uint16_t)((f << CFG_FAULT_SHIFT) | (active_high ? CFG_POL : 0) |
                            ((mode == TMP1075_ALERT_INTERRUPT) ? CFG_TM : 0));
    return update_cfg(d, CFG_FAULT_MASK | CFG_POL | CFG_TM | CFG_OS, v);
}
