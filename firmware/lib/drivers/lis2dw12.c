/*
 * lis2dw12.c
 *
 * See lis2dw12.h. Register values from the LIS2DW12 datasheet (DocID
 * 028070) and ST's application note AN5038.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#include "lis2dw12.h"
#include "hal_time.h"

#include <stdlib.h>

/* Registers */
#define REG_WHO_AM_I        0x0F
#define REG_CTRL1           0x20
#define REG_CTRL2           0x21
#define REG_CTRL3           0x22
#define REG_CTRL4_INT1      0x23
#define REG_CTRL6           0x25
#define REG_STATUS          0x27
#define REG_OUT_X_L         0x28
#define REG_WAKE_UP_THS     0x34
#define REG_WAKE_UP_DUR     0x35
#define REG_WAKE_UP_SRC     0x38
#define REG_ALL_INT_SRC     0x3B
#define REG_CTRL7           0x3F

/* Bits and values */
#define CTRL1_PD            0x00    /* power-down */
#define CTRL1_50HZ_HP       0x44    /* ODR 50 Hz, high-performance */
#define CTRL1_12HZ5_LP1     0x20    /* ODR 12.5 Hz, low-power mode 1 */
#define CTRL2_SOFT_RESET    0x40
#define CTRL2_BDU           0x08
#define CTRL2_IF_ADD_INC    0x04
#define CTRL3_LIR           0x10    /* latched interrupts */
#define CTRL3_ST_POS        0x40
#define CTRL4_INT1_WU       0x20
#define CTRL6_FS_2G         0x00
#define CTRL6_FS_4G         0x10
#define CTRL7_INT_ENABLE    0x20
#define STATUS_DRDY         0x01
#define WAKE_UP_SRC_WU_IA   0x08

#define MG_PER_LSB_4G_X1000 488     /* 0.488 mg/LSB, 14-bit, +/-4 g */
#define WAKE_STEP_MG_2G     31      /* FS/64 at +/-2 g = 31.25 mg */
#define READ_TIMEOUT_MS     200

static int32_t wr(lis2dw12_s *d, uint8_t reg, uint8_t v)
{
    return hal_i2c_write_reg(d->bus, d->addr, reg, v);
}

static int32_t rd(lis2dw12_s *d, uint8_t reg, uint8_t *buf, size_t n)
{
    return hal_i2c_read_regs(d->bus, d->addr, reg, buf, n);
}

static int32_t set_measure(lis2dw12_s *d)
{
    int32_t err = wr(d, REG_CTRL7, 0x00);               /* interrupts off */
    if (err == 0) err = wr(d, REG_CTRL4_INT1, 0x00);
    if (err == 0) err = wr(d, REG_CTRL3, 0x00);
    if (err == 0) err = wr(d, REG_CTRL6, CTRL6_FS_4G);
    if (err == 0) err = wr(d, REG_CTRL1, CTRL1_50HZ_HP);
    return err;
}

static int32_t op_start(hal_accel_s *acc)
{
    lis2dw12_s *d = (lis2dw12_s *)acc;
    int32_t err = set_measure(d);
    if (err == 0) {
        hal_delay_ms(40);                               /* first samples settle */
    }
    return err;
}

static int32_t op_stop(hal_accel_s *acc)
{
    lis2dw12_s *d = (lis2dw12_s *)acc;
    int32_t err = wr(d, REG_CTRL7, 0x00);
    if (err == 0) err = wr(d, REG_CTRL4_INT1, 0x00);
    if (err == 0) err = wr(d, REG_CTRL1, CTRL1_PD);
    return err;
}

static int32_t read_raw_mg(lis2dw12_s *d, int32_t mg[3])
{
    uint8_t b[6];
    int32_t err = rd(d, REG_OUT_X_L, b, sizeof(b));
    if (err != 0) {
        return err;
    }
    for (int i = 0; i < 3; i++) {
        int16_t raw = (int16_t)((uint16_t)b[2 * i] | ((uint16_t)b[2 * i + 1] << 8));
        mg[i] = ((int32_t)(raw >> 2) * MG_PER_LSB_4G_X1000) / 1000;
    }
    return 0;
}

static int32_t wait_drdy(lis2dw12_s *d)
{
    uint32_t t0 = hal_uptime_ms();
    for (;;) {
        uint8_t st;
        int32_t err = rd(d, REG_STATUS, &st, 1);
        if (err != 0) {
            return err;
        }
        if (st & STATUS_DRDY) {
            return 0;
        }
        if ((uint32_t)(hal_uptime_ms() - t0) > READ_TIMEOUT_MS) {
            return -ETIMEDOUT;
        }
        hal_delay_ms(5);
    }
}

static int32_t op_read(hal_accel_s *acc, hal_accel_sample_s *s)
{
    lis2dw12_s *d = (lis2dw12_s *)acc;
    int32_t err = wait_drdy(d);
    int32_t mg[3];
    if (err == 0) {
        err = read_raw_mg(d, mg);
    }
    if (err == 0) {
        s->x_mg = (int16_t)mg[0];
        s->y_mg = (int16_t)mg[1];
        s->z_mg = (int16_t)mg[2];
    }
    return err;
}

static int32_t op_arm_wake(hal_accel_s *acc, uint16_t thresh_mg)
{
    lis2dw12_s *d = (lis2dw12_s *)acc;
    uint32_t steps = (thresh_mg + WAKE_STEP_MG_2G / 2) / WAKE_STEP_MG_2G;
    if (steps < 1) {
        steps = 1;
    }
    if (steps > 63) {
        steps = 63;
    }
    uint8_t junk;
    int32_t err = wr(d, REG_CTRL7, 0x00);
    if (err == 0) err = wr(d, REG_CTRL1, CTRL1_12HZ5_LP1);
    if (err == 0) err = wr(d, REG_CTRL6, CTRL6_FS_2G);
    if (err == 0) err = wr(d, REG_CTRL3, CTRL3_LIR);            /* push-pull, active high, latched */
    if (err == 0) err = wr(d, REG_WAKE_UP_DUR, 0x00);           /* one sample over threshold */
    if (err == 0) err = wr(d, REG_WAKE_UP_THS, (uint8_t)steps);
    if (err == 0) {
        hal_delay_ms(250);          /* let the high-pass filter settle at rest */
        err = rd(d, REG_ALL_INT_SRC, &junk, 1);                 /* clear anything from the switch */
    }
    if (err == 0) err = wr(d, REG_CTRL4_INT1, CTRL4_INT1_WU);
    if (err == 0) err = wr(d, REG_CTRL7, CTRL7_INT_ENABLE);
    if (err == 0) err = rd(d, REG_WAKE_UP_SRC, &junk, 1);       /* start with INT1 low */
    return err;
}

static int32_t op_ack_wake(hal_accel_s *acc, bool *motion)
{
    lis2dw12_s *d = (lis2dw12_s *)acc;
    uint8_t src = 0;
    int32_t err = rd(d, REG_WAKE_UP_SRC, &src, 1);             /* reading clears the latch */
    *motion = (err == 0) && (src & WAKE_UP_SRC_WU_IA);
    return err;
}

int32_t lis2dw12_init(lis2dw12_s *d, hal_i2c_s *bus, uint8_t addr)
{
    if (d == NULL || bus == NULL) {
        return -EINVAL;
    }
    d->bus = bus;
    d->addr = addr;
    d->hal.start = op_start;
    d->hal.stop = op_stop;
    d->hal.read = op_read;
    d->hal.arm_wake = op_arm_wake;
    d->hal.ack_wake = op_ack_wake;

    uint8_t who = 0;
    int32_t err = rd(d, REG_WHO_AM_I, &who, 1);
    if (err != 0) {
        return err;
    }
    if (who != LIS2DW12_WHO_AM_I_VAL) {
        return -ENODEV;
    }
    err = wr(d, REG_CTRL2, CTRL2_SOFT_RESET);
    hal_delay_ms(5);
    if (err == 0) err = wr(d, REG_CTRL2, CTRL2_BDU | CTRL2_IF_ADD_INC);
    if (err == 0) err = op_stop(&d->hal);
    return err;
}

hal_accel_s *lis2dw12_accel(lis2dw12_s *d)
{
    return &d->hal;
}

int32_t lis2dw12_read_reg(lis2dw12_s *d, uint8_t reg, uint8_t *val)
{
    return rd(d, reg, val, 1);
}

static int32_t average(lis2dw12_s *d, int32_t out[3], int n)
{
    int32_t sum[3] = { 0 }, v[3];
    int32_t err = wait_drdy(d);
    if (err == 0) err = read_raw_mg(d, v);          /* discard one */
    for (int k = 0; k < n && err == 0; k++) {
        err = wait_drdy(d);
        if (err == 0) err = read_raw_mg(d, v);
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
    int32_t off[3], on[3];
    int32_t err = set_measure(d);
    if (err == 0) {
        hal_delay_ms(100);
        err = average(d, off, 5);
    }
    if (err == 0) err = wr(d, REG_CTRL3, CTRL3_ST_POS);
    if (err == 0) {
        hal_delay_ms(100);
        err = average(d, on, 5);
    }
    (void)wr(d, REG_CTRL3, 0x00);
    for (int i = 0; i < 3 && err == 0; i++) {
        delta_mg[i] = (int16_t)abs((int)(on[i] - off[i]));
    }
    return err;
}
