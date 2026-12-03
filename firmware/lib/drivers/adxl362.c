/*
 * adxl362.c
 *
 * ADXL362 driver, see adxl362.h. Register numbers from the ADXL362
 * datasheet (Rev. F), Table 11.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#include "adxl362.h"
#include "hal_time.h"

#include <string.h>

#define DATA_READY_TRIES    25          /* x 10 ms; covers the ~6 Hz wake-up mode */
#define DATA_READY_POLL_MS  10
#define ARM_SETTLE_MS       400         /* two wake-up samples: one sets the reference */

static adxl362_s *from_accel(hal_accel_s *acc)
{
    return (adxl362_s *)acc;            /* accel is the first member */
}

/* --- Registers --- */

int32_t adxl362_read_reg(adxl362_s *dev, uint8_t addr, uint8_t *val)
{
    if (dev == NULL || val == NULL) {
        return -EINVAL;
    }
    const uint8_t tx[3] = { ADXL362_CMD_READ_REG, addr, 0x00 };
    uint8_t rx[3] = { 0 };
    int32_t err = hal_spi_transfer(dev->spi, tx, rx, sizeof(tx));
    if (err != 0) {
        return err;
    }
    *val = rx[2];                       /* the part answers during the third byte */
    return 0;
}

int32_t adxl362_write_reg(adxl362_s *dev, uint8_t addr, uint8_t val)
{
    if (dev == NULL) {
        return -EINVAL;
    }
    const uint8_t tx[3] = { ADXL362_CMD_WRITE_REG, addr, val };
    return hal_spi_write(dev->spi, tx, sizeof(tx));
}

/* Read-modify-write of the bits in mask */
static int32_t update_reg(adxl362_s *dev, uint8_t addr, uint8_t mask, uint8_t bits)
{
    uint8_t val;
    int32_t err = adxl362_read_reg(dev, addr, &val);
    if (err != 0) {
        return err;
    }
    val = (uint8_t)((val & ~mask) | (bits & mask));
    return adxl362_write_reg(dev, addr, val);
}

int32_t adxl362_read_id(adxl362_s *dev, adxl362_id_s *id)
{
    if (dev == NULL || id == NULL) {
        return -EINVAL;
    }
    /* One burst: the address auto-increments through 0x00..0x03 */
    const uint8_t tx[6] = { ADXL362_CMD_READ_REG, ADXL362_REG_DEVID_AD };
    uint8_t rx[6] = { 0 };
    int32_t err = hal_spi_transfer(dev->spi, tx, rx, sizeof(tx));
    if (err != 0) {
        return err;
    }
    id->devid_ad  = rx[2];
    id->devid_mst = rx[3];
    id->part_id   = rx[4];
    id->rev_id    = rx[5];
    return 0;
}

int32_t adxl362_read_status(adxl362_s *dev, uint8_t *status)
{
    return adxl362_read_reg(dev, ADXL362_REG_STATUS, status);
}

/* --- Measuring --- */

int32_t adxl362_start(adxl362_s *dev)
{
    return update_reg(dev, ADXL362_REG_POWER_CTL, ADXL362_MEASURE_MASK, ADXL362_MEASURE_ON);
}

int32_t adxl362_stop(adxl362_s *dev)
{
    return update_reg(dev, ADXL362_REG_POWER_CTL, ADXL362_MEASURE_MASK, ADXL362_MEASURE_STANDBY);
}

static int32_t wait_data_ready(adxl362_s *dev)
{
    for (int i = 0; i < DATA_READY_TRIES; i++) {
        uint8_t status;
        int32_t err = adxl362_read_status(dev, &status);
        if (err != 0) {
            return err;
        }
        if (status & ADXL362_STATUS_DATA_READY) {
            return 0;
        }
        hal_delay_ms(DATA_READY_POLL_MS);
    }
    return -ETIMEDOUT;                  /* not measuring? */
}

int32_t adxl362_read_xyz(adxl362_s *dev, hal_accel_sample_s *s)
{
    if (dev == NULL || s == NULL) {
        return -EINVAL;
    }
    int32_t err = wait_data_ready(dev);
    if (err != 0) {
        return err;
    }

    /* X_L, X_H, Y_L, Y_H, Z_L, Z_H in one burst. 12-bit, and the H byte is
     * already sign-extended, so L | H << 8 is the value. 1 mg/LSB at 2 g. */
    const uint8_t tx[8] = { ADXL362_CMD_READ_REG, ADXL362_REG_XDATA_L };
    uint8_t rx[8] = { 0 };
    err = hal_spi_transfer(dev->spi, tx, rx, sizeof(tx));
    if (err != 0) {
        return err;
    }
    s->x_mg = (int16_t)((rx[3] << 8) | rx[2]);
    s->y_mg = (int16_t)((rx[5] << 8) | rx[4]);
    s->z_mg = (int16_t)((rx[7] << 8) | rx[6]);
    return 0;
}

/* --- Wake on motion --- */

int32_t adxl362_arm_wake(adxl362_s *dev, uint16_t thresh_mg)
{
    if (dev == NULL) {
        return -EINVAL;
    }
    if (thresh_mg > ADXL362_THRESH_MAX) {
        thresh_mg = ADXL362_THRESH_MAX;
    }

    /* Configure in standby, turn measurement on last (datasheet) */
    const struct {
        uint8_t reg;
        uint8_t val;
    } seq[] = {
        { ADXL362_REG_POWER_CTL,      ADXL362_MEASURE_STANDBY },
        { ADXL362_REG_THRESH_ACT_L,   (uint8_t)(thresh_mg & 0xFF) },
        { ADXL362_REG_THRESH_ACT_H,   (uint8_t)(thresh_mg >> 8) },
        /* Referenced: compares against where the board was resting when
         * this was armed, so gravity and tilt don't count as motion.
         * TIME_ACT is skipped; wake-up mode ignores it. */
        { ADXL362_REG_ACT_INACT_CTL,  ADXL362_ACT_EN | ADXL362_ACT_REF },
        { ADXL362_REG_INTMAP1,        ADXL362_INT_ACT },      /* active high */
        { ADXL362_REG_POWER_CTL,      ADXL362_WAKEUP | ADXL362_MEASURE_ON },
    };
    for (size_t i = 0; i < sizeof(seq) / sizeof(seq[0]); i++) {
        int32_t err = adxl362_write_reg(dev, seq[i].reg, seq[i].val);
        if (err != 0) {
            return err;
        }
    }

    /* Let the reference settle, then clear anything that latched while
     * the board was still being set down */
    hal_delay_ms(ARM_SETTLE_MS);
    uint8_t status;
    return adxl362_read_status(dev, &status);
}

/* --- hal_accel_s glue --- */

static int32_t accel_start(hal_accel_s *acc)
{
    return adxl362_start(from_accel(acc));
}

static int32_t accel_stop(hal_accel_s *acc)
{
    return adxl362_stop(from_accel(acc));
}

static int32_t accel_read(hal_accel_s *acc, hal_accel_sample_s *s)
{
    return adxl362_read_xyz(from_accel(acc), s);
}

static int32_t accel_arm_wake(hal_accel_s *acc, uint16_t thresh_mg)
{
    return adxl362_arm_wake(from_accel(acc), thresh_mg);
}

static int32_t accel_ack_wake(hal_accel_s *acc, bool *motion)
{
    uint8_t status = 0;
    int32_t err = adxl362_read_status(from_accel(acc), &status);
    *motion = (err == 0) && (status & ADXL362_STATUS_ACT);
    return err;
}

/* --- Setup --- */

hal_accel_s *adxl362_accel(adxl362_s *dev)
{
    return (dev == NULL) ? NULL : &dev->accel;
}

int32_t adxl362_init(adxl362_s *dev, hal_spi_s *spi)
{
    if (dev == NULL || spi == NULL) {
        return -EINVAL;
    }
    memset(dev, 0, sizeof(*dev));
    dev->spi            = spi;
    dev->accel.start    = accel_start;
    dev->accel.stop     = accel_stop;
    dev->accel.read     = accel_read;
    dev->accel.arm_wake = accel_arm_wake;
    dev->accel.ack_wake = accel_ack_wake;

    int32_t err = adxl362_write_reg(dev, ADXL362_REG_SOFT_RESET, ADXL362_SOFT_RESET);
    if (err != 0) {
        return err;
    }
    hal_delay_ms(ADXL362_SOFT_RESET_MS);

    adxl362_id_s id;
    err = adxl362_read_id(dev, &id);
    if (err != 0) {
        return err;
    }
    if (id.devid_ad != ADXL362_DEVID_AD || id.devid_mst != ADXL362_DEVID_MST ||
        id.part_id != ADXL362_PART_ID) {
        return -ENODEV;
    }
    return 0;
}
