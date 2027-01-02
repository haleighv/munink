/*
 * lis2dw12.c
 *
 * See lis2dw12.h.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#include "lis2dw12.h"
#include "hal_time.h"

#include <stdlib.h>
#include <string.h>

/* CTRL1 */
#define CTRL1_ODR_SHIFT         4
#define CTRL1_MODE_LP           0x00
#define CTRL1_MODE_HP           0x04
/* CTRL2 */
#define CTRL2_BOOT              0x80
#define CTRL2_SOFT_RESET        0x40
#define CTRL2_BDU               0x08
#define CTRL2_IF_ADD_INC        0x04
/* CTRL3 */
#define CTRL3_ST_POS            0x40
#define CTRL3_ST_MASK           0xC0
#define CTRL3_PP_OD             0x20    /* 1: open drain */
#define CTRL3_LIR               0x10
#define CTRL3_H_LACTIVE         0x08    /* 1: active low */
/* CTRL6 */
#define CTRL6_BW_SHIFT          6
#define CTRL6_FS_SHIFT          4
#define CTRL6_FDS               0x08
#define CTRL6_LOW_NOISE         0x04
/* CTRL7 */
#define CTRL7_DRDY_PULSED       0x80
#define CTRL7_INT2_ON_INT1      0x40
#define CTRL7_INT_ENABLE        0x20
#define CTRL7_USR_OFF_ON_OUT    0x10
#define CTRL7_USR_OFF_ON_WU     0x08
#define CTRL7_USR_OFF_W         0x04    /* 1: 15.6 mg/LSB, 0: 0.977 mg/LSB */
#define CTRL7_LPASS_ON6D        0x01
/* STATUS */
#define STATUS_DRDY             0x01
/* WAKE_UP_THS */
#define WUT_SINGLE_DOUBLE_TAP   0x80
#define WUT_SLEEP_ON            0x40
#define WUT_WK_THS_MASK         0x3F
/* WAKE_UP_DUR */
#define WUD_FF_DUR5             0x80
#define WUD_WAKE_DUR_SHIFT      5
#define WUD_WAKE_DUR_MASK       0x60
#define WUD_STATIONARY          0x10
#define WUD_SLEEP_DUR_MASK      0x0F
/* TAP_THS_X */
#define TTX_4D_EN               0x80
#define TTX_6D_THS_SHIFT        5
/* FIFO */
#define FIFO_MODE_SHIFT         5
#define FIFO_FTH_MASK           0x1F
#define FIFO_SAMPLES_FTH        0x80
#define FIFO_SAMPLES_OVR        0x40
#define FIFO_SAMPLES_DIFF       0x3F

#define READ_TIMEOUT_MS         200

int32_t lis2dw12_write_reg(lis2dw12_s *d, uint8_t reg, uint8_t v)
{
    return hal_i2c_write_reg(d->bus, d->addr, reg, v);
}

int32_t lis2dw12_read_reg(lis2dw12_s *d, uint8_t reg, uint8_t *v)
{
    return hal_i2c_read_regs(d->bus, d->addr, reg, v, 1);
}

static int32_t rd(lis2dw12_s *d, uint8_t reg, uint8_t *buf, size_t n)
{
    return hal_i2c_read_regs(d->bus, d->addr, reg, buf, n);
}

static int32_t update(lis2dw12_s *d, uint8_t reg, uint8_t mask, uint8_t val)
{
    uint8_t v;
    int32_t err = lis2dw12_read_reg(d, reg, &v);
    if (err != 0) {
        return err;
    }
    return lis2dw12_write_reg(d, reg, (uint8_t)((v & ~mask) | (val & mask)));
}

/* FS in mg: thresholds scale with it */
static uint16_t fs_mg(lis2dw12_fs_t fs)
{
    return (uint16_t)(2000u << fs);
}

/* --- Reset and identity --- */

int32_t lis2dw12_soft_reset(lis2dw12_s *d)
{
    int32_t err = lis2dw12_write_reg(d, LIS2DW12_REG_CTRL2, CTRL2_SOFT_RESET);
    hal_delay_ms(5);
    if (err == 0) {
        err = lis2dw12_write_reg(d, LIS2DW12_REG_CTRL2, CTRL2_BDU | CTRL2_IF_ADD_INC);
    }
    if (err == 0) {
        d->cfg.odr = LIS2DW12_ODR_OFF;
    }
    return err;
}

int32_t lis2dw12_reboot(lis2dw12_s *d)
{
    int32_t err = update(d, LIS2DW12_REG_CTRL2, CTRL2_BOOT, CTRL2_BOOT);
    hal_delay_ms(20);
    return err;
}

/* --- Measurement --- */

uint32_t lis2dw12_ug_per_lsb(const lis2dw12_config_s *cfg)
{
    /* 14-bit: 244 ug/LSB at +/-2 g, doubling per range; 12-bit (LP1): 4x */
    uint32_t ug = 244u << cfg->fs;
    return (cfg->mode == LIS2DW12_MODE_LOW_POWER_1) ? ug * 4u : ug;
}

int32_t lis2dw12_configure(lis2dw12_s *d, const lis2dw12_config_s *c)
{
    if (c == NULL || c->odr > LIS2DW12_ODR_1600HZ || c->mode > LIS2DW12_MODE_LOW_POWER_4 ||
        c->fs > LIS2DW12_FS_16G || c->bandwidth > LIS2DW12_BW_ODR_20) {
        return -EINVAL;
    }
    uint8_t ctrl1;
    if (c->mode == LIS2DW12_MODE_HIGH_PERFORMANCE) {
        ctrl1 = (uint8_t)((c->odr << CTRL1_ODR_SHIFT) | CTRL1_MODE_HP);
    } else {
        if (c->odr > LIS2DW12_ODR_200HZ) {
            return -EINVAL;                     /* low-power modes top out at 200 Hz */
        }
        ctrl1 = (uint8_t)((c->odr << CTRL1_ODR_SHIFT) | CTRL1_MODE_LP | (c->mode - LIS2DW12_MODE_LOW_POWER_1));
    }
    uint8_t ctrl6 = (uint8_t)((c->bandwidth << CTRL6_BW_SHIFT) | (c->fs << CTRL6_FS_SHIFT) |
                              (c->high_pass ? CTRL6_FDS : 0) | (c->low_noise ? CTRL6_LOW_NOISE : 0));
    int32_t err = lis2dw12_write_reg(d, LIS2DW12_REG_CTRL6, ctrl6);
    if (err == 0) {
        err = lis2dw12_write_reg(d, LIS2DW12_REG_CTRL1, ctrl1);
    }
    if (err == 0) {
        d->cfg = *c;
    }
    return err;
}

int32_t lis2dw12_get_config(lis2dw12_s *d, lis2dw12_config_s *c)
{
    *c = d->cfg;
    return 0;
}

int32_t lis2dw12_power_down(lis2dw12_s *d)
{
    int32_t err = update(d, LIS2DW12_REG_CTRL1, 0xF0, 0x00);
    if (err == 0) {
        d->cfg.odr = LIS2DW12_ODR_OFF;
    }
    return err;
}

int32_t lis2dw12_data_ready(lis2dw12_s *d, bool *ready)
{
    uint8_t st;
    int32_t err = lis2dw12_read_reg(d, LIS2DW12_REG_STATUS, &st);
    if (err == 0) {
        *ready = (st & STATUS_DRDY) != 0;
    }
    return err;
}

int32_t lis2dw12_read_raw(lis2dw12_s *d, int16_t raw[3])
{
    uint8_t b[6];
    int32_t err = rd(d, LIS2DW12_REG_OUT_X_L, b, sizeof(b));
    if (err == 0) {
        for (int i = 0; i < 3; i++) {
            raw[i] = (int16_t)((uint16_t)b[2 * i] | ((uint16_t)b[2 * i + 1] << 8));
        }
    }
    return err;
}

static int16_t scale(lis2dw12_s *d, int16_t raw)
{
    int32_t v = (d->cfg.mode == LIS2DW12_MODE_LOW_POWER_1) ? (raw >> 4) : (raw >> 2);
    return (int16_t)((v * (int32_t)lis2dw12_ug_per_lsb(&d->cfg)) / 1000);
}

int32_t lis2dw12_read_mg(lis2dw12_s *d, int16_t mg[3])
{
    int16_t raw[3];
    int32_t err = lis2dw12_read_raw(d, raw);
    if (err == 0) {
        for (int i = 0; i < 3; i++) {
            mg[i] = scale(d, raw[i]);
        }
    }
    return err;
}

int32_t lis2dw12_wait_read_mg(lis2dw12_s *d, int16_t mg[3], uint32_t timeout_ms)
{
    uint32_t t0 = hal_uptime_ms();
    for (;;) {
        bool ready;
        int32_t err = lis2dw12_data_ready(d, &ready);
        if (err != 0) {
            return err;
        }
        if (ready) {
            return lis2dw12_read_mg(d, mg);
        }
        if ((uint32_t)(hal_uptime_ms() - t0) > timeout_ms) {
            return -ETIMEDOUT;
        }
        hal_delay_ms(5);
    }
}

int32_t lis2dw12_read_temperature_mc(lis2dw12_s *d, int32_t *mc)
{
    uint8_t b[2];
    int32_t err = rd(d, LIS2DW12_REG_OUT_T_L, b, 2);
    if (err == 0) {
        int16_t raw = (int16_t)((uint16_t)b[0] | ((uint16_t)b[1] << 8));
        /* 12-bit left-justified, 16 LSB per C, 0 = 25 C */
        *mc = 25000 + ((int32_t)(raw >> 4) * 1000) / 16;
    }
    return err;
}

static int32_t average(lis2dw12_s *d, int32_t out[3], int n)
{
    int32_t sum[3] = { 0 };
    int16_t v[3];
    int32_t err = lis2dw12_wait_read_mg(d, v, READ_TIMEOUT_MS);     /* discard one */
    for (int k = 0; k < n && err == 0; k++) {
        err = lis2dw12_wait_read_mg(d, v, READ_TIMEOUT_MS);
        for (int i = 0; i < 3 && err == 0; i++) {
            sum[i] += v[i];
        }
    }
    for (int i = 0; i < 3; i++) {
        out[i] = sum[i] / n;
    }
    return err;
}

int32_t lis2dw12_self_test(lis2dw12_s *d, int16_t delta_mg[3])
{
    lis2dw12_config_s c = LIS2DW12_CONFIG_DEFAULT;
    int32_t off[3], on[3];
    int32_t err = update(d, LIS2DW12_REG_CTRL3, CTRL3_ST_MASK, 0);
    if (err == 0) err = lis2dw12_configure(d, &c);
    if (err == 0) {
        hal_delay_ms(100);
        err = average(d, off, 5);
    }
    if (err == 0) err = update(d, LIS2DW12_REG_CTRL3, CTRL3_ST_MASK, CTRL3_ST_POS);
    if (err == 0) {
        hal_delay_ms(100);
        err = average(d, on, 5);
    }
    (void)update(d, LIS2DW12_REG_CTRL3, CTRL3_ST_MASK, 0);
    for (int i = 0; i < 3 && err == 0; i++) {
        delta_mg[i] = (int16_t)abs((int)(on[i] - off[i]));
    }
    return err;
}

int32_t lis2dw12_set_offsets_mg(lis2dw12_s *d, const int16_t mg[3], bool on_output, bool on_wake_up)
{
    bool coarse = false;
    for (int i = 0; i < 3; i++) {
        if (mg[i] > 124 || mg[i] < -124) {
            coarse = true;
        }
    }
    for (int i = 0; i < 3; i++) {
        /* 0.977 mg/LSB or 15.625 mg/LSB, signed 8-bit */
        int32_t lsb = coarse ? ((int32_t)mg[i] * 1000) / 15625 : ((int32_t)mg[i] * 1000) / 977;
        if (lsb > 127) {
            lsb = 127;
        } else if (lsb < -127) {
            lsb = -127;
        }
        int32_t err = lis2dw12_write_reg(d, (uint8_t)(LIS2DW12_REG_X_OFS_USR + i), (uint8_t)(int8_t)lsb);
        if (err != 0) {
            return err;
        }
    }
    uint8_t v = (uint8_t)((on_output ? CTRL7_USR_OFF_ON_OUT : 0) | (on_wake_up ? CTRL7_USR_OFF_ON_WU : 0) |
                          (coarse ? CTRL7_USR_OFF_W : 0));
    return update(d, LIS2DW12_REG_CTRL7, CTRL7_USR_OFF_ON_OUT | CTRL7_USR_OFF_ON_WU | CTRL7_USR_OFF_W, v);
}

/* --- Interrupts --- */

int32_t lis2dw12_set_interrupt_pins(lis2dw12_s *d, bool push_pull, bool active_high, bool latched,
                                    bool data_ready_pulsed, bool int2_on_int1)
{
    uint8_t c3 = (uint8_t)((push_pull ? 0 : CTRL3_PP_OD) | (latched ? CTRL3_LIR : 0) |
                           (active_high ? 0 : CTRL3_H_LACTIVE));
    int32_t err = update(d, LIS2DW12_REG_CTRL3, CTRL3_PP_OD | CTRL3_LIR | CTRL3_H_LACTIVE, c3);
    if (err != 0) {
        return err;
    }
    uint8_t c7 = (uint8_t)((data_ready_pulsed ? CTRL7_DRDY_PULSED : 0) | (int2_on_int1 ? CTRL7_INT2_ON_INT1 : 0));
    return update(d, LIS2DW12_REG_CTRL7, CTRL7_DRDY_PULSED | CTRL7_INT2_ON_INT1, c7);
}

int32_t lis2dw12_route_int1(lis2dw12_s *d, uint8_t sources)
{
    return lis2dw12_write_reg(d, LIS2DW12_REG_CTRL4_INT1, sources);
}

int32_t lis2dw12_route_int2(lis2dw12_s *d, uint8_t sources)
{
    return lis2dw12_write_reg(d, LIS2DW12_REG_CTRL5_INT2, sources);
}

int32_t lis2dw12_enable_functions(lis2dw12_s *d, bool enable)
{
    return update(d, LIS2DW12_REG_CTRL7, CTRL7_INT_ENABLE, enable ? CTRL7_INT_ENABLE : 0);
}

/* --- Embedded functions --- */

int32_t lis2dw12_set_wake_up(lis2dw12_s *d, uint16_t threshold_mg, uint8_t duration)
{
    if (duration > 3) {
        return -EINVAL;
    }
    uint32_t step = fs_mg(d->cfg.fs) / 64u;             /* FS/64 */
    uint32_t ths = (threshold_mg + step / 2) / step;
    if (ths < 1) {
        ths = 1;
    } else if (ths > 63) {
        ths = 63;
    }
    int32_t err = update(d, LIS2DW12_REG_WAKE_UP_THS, WUT_WK_THS_MASK, (uint8_t)ths);
    if (err != 0) {
        return err;
    }
    return update(d, LIS2DW12_REG_WAKE_UP_DUR, WUD_WAKE_DUR_MASK, (uint8_t)(duration << WUD_WAKE_DUR_SHIFT));
}

int32_t lis2dw12_set_inactivity(lis2dw12_s *d, bool enable, uint8_t sleep_duration, bool stationary)
{
    if (sleep_duration > 15) {
        return -EINVAL;
    }
    int32_t err = update(d, LIS2DW12_REG_WAKE_UP_DUR, WUD_STATIONARY | WUD_SLEEP_DUR_MASK,
                         (uint8_t)((stationary ? WUD_STATIONARY : 0) | sleep_duration));
    if (err != 0) {
        return err;
    }
    return update(d, LIS2DW12_REG_WAKE_UP_THS, WUT_SLEEP_ON, enable ? WUT_SLEEP_ON : 0);
}

int32_t lis2dw12_set_free_fall(lis2dw12_s *d, uint16_t threshold_mg, uint8_t duration)
{
    /* FF_THS codes (from the datasheet): 5, 7, 8, 10, 11, 13, 15, 16 LSB
     * of 31.25 mg */
    static const uint16_t ths_mg[8] = { 156, 219, 250, 312, 344, 406, 469, 500 };
    if (duration > 63) {
        return -EINVAL;
    }
    uint8_t code = 0;
    for (uint8_t i = 1; i < 8; i++) {
        if (abs((int)ths_mg[i] - (int)threshold_mg) < abs((int)ths_mg[code] - (int)threshold_mg)) {
            code = i;
        }
    }
    int32_t err = lis2dw12_write_reg(d, LIS2DW12_REG_FREE_FALL, (uint8_t)(((duration & 0x1F) << 3) | code));
    if (err != 0) {
        return err;
    }
    return update(d, LIS2DW12_REG_WAKE_UP_DUR, WUD_FF_DUR5, (duration & 0x20) ? WUD_FF_DUR5 : 0);
}

int32_t lis2dw12_set_tap(lis2dw12_s *d, const lis2dw12_tap_s *t)
{
    if (t == NULL || t->priority > 7 || t->shock > 3 || t->quiet > 3 || t->latency > 15) {
        return -EINVAL;
    }
    uint32_t step = fs_mg(d->cfg.fs) / 32u;             /* FS/32 */
    uint8_t ths[3];
    for (int i = 0; i < 3; i++) {
        uint32_t v = (t->threshold_mg[i] + step / 2) / step;
        ths[i] = (uint8_t)((v > 31) ? 31 : v);
    }
    int32_t err = update(d, LIS2DW12_REG_TAP_THS_X, 0x1F, ths[0]);
    if (err == 0) err = lis2dw12_write_reg(d, LIS2DW12_REG_TAP_THS_Y, (uint8_t)((t->priority << 5) | ths[1]));
    if (err == 0) err = lis2dw12_write_reg(d, LIS2DW12_REG_TAP_THS_Z, (uint8_t)(((t->axes & 7) << 5) | ths[2]));
    if (err == 0) err = lis2dw12_write_reg(d, LIS2DW12_REG_INT_DUR,
                                           (uint8_t)((t->latency << 4) | (t->quiet << 2) | t->shock));
    if (err == 0) err = update(d, LIS2DW12_REG_WAKE_UP_THS, WUT_SINGLE_DOUBLE_TAP,
                               t->double_tap ? WUT_SINGLE_DOUBLE_TAP : 0);
    return err;
}

int32_t lis2dw12_set_orientation(lis2dw12_s *d, lis2dw12_6d_threshold_t threshold, bool four_d, bool low_pass)
{
    int32_t err = update(d, LIS2DW12_REG_TAP_THS_X, TTX_4D_EN | (3 << TTX_6D_THS_SHIFT),
                         (uint8_t)((four_d ? TTX_4D_EN : 0) | ((threshold & 3) << TTX_6D_THS_SHIFT)));
    if (err != 0) {
        return err;
    }
    return update(d, LIS2DW12_REG_CTRL7, CTRL7_LPASS_ON6D, low_pass ? CTRL7_LPASS_ON6D : 0);
}

int32_t lis2dw12_read_events(lis2dw12_s *d, lis2dw12_events_s *ev)
{
    uint8_t s[4];       /* WAKE_UP_SRC, TAP_SRC, SIXD_SRC, ALL_INT_SRC */
    if (ev == NULL) {
        return -EINVAL;
    }
    int32_t err = rd(d, LIS2DW12_REG_WAKE_UP_SRC, s, sizeof(s));
    if (err != 0) {
        return err;
    }
    memset(ev, 0, sizeof(*ev));
    ev->free_fall          = (s[0] & 0x20) != 0;
    ev->sleep              = (s[0] & 0x10) != 0;
    ev->wake_up            = (s[0] & 0x08) != 0;
    ev->wake_axes          = s[0] & 0x07;
    ev->single_tap         = (s[1] & 0x20) != 0;
    ev->double_tap         = (s[1] & 0x10) != 0;
    ev->tap_negative       = (s[1] & 0x08) != 0;
    ev->tap_axes           = s[1] & 0x07;
    ev->orientation_change = (s[2] & 0x40) != 0;
    ev->orientation        = s[2] & 0x3F;
    ev->sleep_change       = (s[3] & 0x20) != 0;
    return 0;
}

/* --- FIFO --- */

int32_t lis2dw12_set_fifo(lis2dw12_s *d, lis2dw12_fifo_mode_t mode, uint8_t threshold)
{
    if (threshold > 31) {
        return -EINVAL;
    }
    return lis2dw12_write_reg(d, LIS2DW12_REG_FIFO_CTRL, (uint8_t)((mode << FIFO_MODE_SHIFT) | threshold));
}

int32_t lis2dw12_read_fifo_status(lis2dw12_s *d, lis2dw12_fifo_status_s *st)
{
    uint8_t v;
    int32_t err = lis2dw12_read_reg(d, LIS2DW12_REG_FIFO_SAMPLES, &v);
    if (err == 0) {
        st->count = v & FIFO_SAMPLES_DIFF;
        st->threshold = (v & FIFO_SAMPLES_FTH) != 0;
        st->overrun = (v & FIFO_SAMPLES_OVR) != 0;
    }
    return err;
}

int32_t lis2dw12_read_fifo_mg(lis2dw12_s *d, int16_t (*mg)[3], uint8_t max, uint8_t *got)
{
    lis2dw12_fifo_status_s st;
    *got = 0;
    int32_t err = lis2dw12_read_fifo_status(d, &st);
    uint8_t n = (st.count < max) ? st.count : max;
    for (uint8_t i = 0; i < n && err == 0; i++) {
        err = lis2dw12_read_mg(d, mg[i]);       /* each read pops one sample */
        if (err == 0) {
            (*got)++;
        }
    }
    return err;
}

/* --- hal_accel view --- */

static int32_t op_start(hal_accel_s *acc)
{
    lis2dw12_s *d = (lis2dw12_s *)acc;
    lis2dw12_config_s c = LIS2DW12_CONFIG_DEFAULT;
    int32_t err = lis2dw12_enable_functions(d, false);
    if (err == 0) err = lis2dw12_route_int1(d, 0);
    if (err == 0) err = lis2dw12_configure(d, &c);
    if (err == 0) {
        hal_delay_ms(40);                               /* first samples settle */
    }
    return err;
}

static int32_t op_stop(hal_accel_s *acc)
{
    lis2dw12_s *d = (lis2dw12_s *)acc;
    int32_t err = lis2dw12_enable_functions(d, false);
    if (err == 0) err = lis2dw12_route_int1(d, 0);
    if (err == 0) err = lis2dw12_power_down(d);
    return err;
}

/* Sample period in ms for the configured rate, rounded up (0 when powered down) */
static uint32_t period_ms(const lis2dw12_config_s *c)
{
    static const uint16_t hz_x10[] = { 0, 16, 125, 250, 500, 1000, 2000, 4000, 8000, 16000 };
    uint32_t i = (uint32_t)c->odr;
    if (i == 0 || i >= sizeof(hz_x10) / sizeof(hz_x10[0])) {
        return 0;
    }
    return (10000u + hz_x10[i] - 1u) / hz_x10[i];
}

/* Latest sample. Another reader (the shake task) may already have taken the
 * new-data flag, so wait at most two sample periods for a fresh one, then
 * read the output registers anyway: with BDU on they hold the last complete
 * sample. Powered down, there's nothing to read. */
static int32_t op_read(hal_accel_s *acc, hal_accel_sample_s *s)
{
    lis2dw12_s *d = (lis2dw12_s *)acc;
    uint32_t p = period_ms(&d->cfg);
    if (p == 0) {
        return -ENODATA;
    }
    int16_t mg[3];
    int32_t err = lis2dw12_wait_read_mg(d, mg, 2u * p);
    if (err == -ETIMEDOUT) {
        err = lis2dw12_read_mg(d, mg);
    }
    if (err == 0) {
        s->x_mg = mg[0];
        s->y_mg = mg[1];
        s->z_mg = mg[2];
    }
    return err;
}

static int32_t op_arm_wake(hal_accel_s *acc, uint16_t thresh_mg)
{
    lis2dw12_s *d = (lis2dw12_s *)acc;
    lis2dw12_config_s c = { LIS2DW12_ODR_12_5HZ, LIS2DW12_MODE_LOW_POWER_1, LIS2DW12_FS_2G,
                            LIS2DW12_BW_ODR_2, false, false };
    lis2dw12_events_s ev;
    int32_t err = lis2dw12_enable_functions(d, false);
    if (err == 0) err = lis2dw12_route_int1(d, 0);
    if (err == 0) err = lis2dw12_configure(d, &c);
    if (err == 0) err = lis2dw12_set_interrupt_pins(d, true, true, true, false, false);
    if (err == 0) err = lis2dw12_set_wake_up(d, thresh_mg, 0);
    if (err == 0) {
        hal_delay_ms(250);          /* let the high-pass filter settle at rest */
        err = lis2dw12_read_events(d, &ev);             /* clear anything from the switch */
    }
    if (err == 0) err = lis2dw12_route_int1(d, LIS2DW12_INT1_WAKE_UP);
    if (err == 0) err = lis2dw12_enable_functions(d, true);
    if (err == 0) err = lis2dw12_read_events(d, &ev);   /* start with INT1 low */
    return err;
}

static int32_t op_ack_wake(hal_accel_s *acc, bool *motion)
{
    lis2dw12_events_s ev;
    int32_t err = lis2dw12_read_events((lis2dw12_s *)acc, &ev);
    *motion = (err == 0) && ev.wake_up;
    return err;
}

hal_accel_s *lis2dw12_accel(lis2dw12_s *d)
{
    return &d->hal;
}

int32_t lis2dw12_init(lis2dw12_s *d, hal_i2c_s *bus, uint8_t addr)
{
    if (d == NULL || bus == NULL) {
        return -EINVAL;
    }
    memset(d, 0, sizeof(*d));
    d->bus = bus;
    d->addr = addr;
    d->hal.start = op_start;
    d->hal.stop = op_stop;
    d->hal.read = op_read;
    d->hal.arm_wake = op_arm_wake;
    d->hal.ack_wake = op_ack_wake;
    d->cfg = (lis2dw12_config_s)LIS2DW12_CONFIG_DEFAULT;
    d->cfg.odr = LIS2DW12_ODR_OFF;

    uint8_t who = 0;
    int32_t err = lis2dw12_read_reg(d, LIS2DW12_REG_WHO_AM_I, &who);
    if (err != 0) {
        return err;
    }
    if (who != LIS2DW12_WHO_AM_I_VAL) {
        return -ENODEV;
    }
    return lis2dw12_soft_reset(d);
}
