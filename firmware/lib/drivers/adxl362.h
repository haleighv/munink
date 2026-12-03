/*
 * adxl362.h
 *
 * Driver for the Analog Devices ADXL362 3-axis accelerometer. Portable:
 * it talks only through a hal_spi_s and hal_time, and implements the
 * hal_accel_s interface for wake-on-motion.
 *
 * Usage:
 *     static adxl362_s accel;
 *     adxl362_init(&accel, spi);        // spi: mode 0, <= 8 MHz
 *     hal_accel_s *acc = adxl362_accel(&accel);
 *
 * Notes:
 * - SPI only (no I2C on this part). Mode 0, up to ADXL362_SCK_HZ_MAX.
 * - No globals: the caller owns the adxl362_s. One task at a time per
 *   instance; the caller serializes.
 * - Returns 0 or a negative errno. -ENODEV from init means the ID
 *   registers didn't match (wiring, or a different part).
 * - Every transaction starts with a command byte: 0x0B read register,
 *   0x0A write register, 0x0D read FIFO. Register reads auto-increment.
 * - Data is 12-bit two's complement, low byte first. The H byte is
 *   already sign-extended, so (int16_t)(L | H << 8) is the value.
 * - Default range is +/-2 g, where 1 LSB = 1 mg.
 * - Change config registers in standby, then set MEASURE last.
 * - Register map from the ADXL362 datasheet (Rev. F), Table 11.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#ifndef ADXL362_H
#define ADXL362_H

#include <stdbool.h>
#include <stdint.h>
#include "hal_accel.h"
#include "hal_spi.h"

#ifdef __cplusplus
extern "C" {
#endif

#define ADXL362_SCK_HZ_MAX      (8 * 1000000UL)

/* SPI commands: first byte of every transaction */
#define ADXL362_CMD_WRITE_REG   0x0A
#define ADXL362_CMD_READ_REG    0x0B
#define ADXL362_CMD_READ_FIFO   0x0D

/* What the ID registers should read */
#define ADXL362_DEVID_AD        0xAD
#define ADXL362_DEVID_MST       0x1D
#define ADXL362_PART_ID         0xF2

/* Activity/inactivity thresholds are 11 bits (1 mg/LSB at +/-2 g) */
#define ADXL362_THRESH_MAX      0x7FF

/* Write to SOFT_RESET to reset; wait 0.5 ms before the next access */
#define ADXL362_SOFT_RESET      0x52    /* 'R' */
#define ADXL362_SOFT_RESET_MS   1

/* --- Register map --- */

#define ADXL362_REG_DEVID_AD        0x00
#define ADXL362_REG_DEVID_MST       0x01
#define ADXL362_REG_PART_ID         0x02
#define ADXL362_REG_REV_ID          0x03
/* 0x04-0x07 reserved */
#define ADXL362_REG_XDATA           0x08    /* 8-bit: X[11:4] */
#define ADXL362_REG_YDATA           0x09
#define ADXL362_REG_ZDATA           0x0A
#define ADXL362_REG_STATUS          0x0B    /* adxl362_status_t; reading clears ACT/INACT */
#define ADXL362_REG_FIFO_ENTRIES_L  0x0C    /* [7:0] */
#define ADXL362_REG_FIFO_ENTRIES_H  0x0D    /* bits 1:0 = [9:8] */
#define ADXL362_REG_XDATA_L         0x0E    /* 12-bit X/Y/Z/temp, L then H */
#define ADXL362_REG_XDATA_H         0x0F
#define ADXL362_REG_YDATA_L         0x10
#define ADXL362_REG_YDATA_H         0x11
#define ADXL362_REG_ZDATA_L         0x12
#define ADXL362_REG_ZDATA_H         0x13
#define ADXL362_REG_TEMP_L          0x14
#define ADXL362_REG_TEMP_H          0x15
/* 0x16-0x1E reserved */
#define ADXL362_REG_SOFT_RESET      0x1F    /* write-only, ADXL362_SOFT_RESET */
#define ADXL362_REG_THRESH_ACT_L    0x20    /* 11-bit unsigned, [7:0] */
#define ADXL362_REG_THRESH_ACT_H    0x21    /* bits 2:0 = [10:8] */
#define ADXL362_REG_TIME_ACT        0x22    /* samples above threshold; ignored in wake-up mode */
#define ADXL362_REG_THRESH_INACT_L  0x23
#define ADXL362_REG_THRESH_INACT_H  0x24
#define ADXL362_REG_TIME_INACT_L    0x25    /* 16-bit sample count */
#define ADXL362_REG_TIME_INACT_H    0x26
#define ADXL362_REG_ACT_INACT_CTL   0x27    /* adxl362_act_inact_ctl_t */
#define ADXL362_REG_FIFO_CONTROL    0x28    /* adxl362_fifo_control_t */
#define ADXL362_REG_FIFO_SAMPLES    0x29    /* watermark [7:0], [8] is FIFO_CONTROL.AH; reset 0x80 */
#define ADXL362_REG_INTMAP1         0x2A    /* adxl362_intmap_t, drives INT1 */
#define ADXL362_REG_INTMAP2         0x2B    /* same bits, drives INT2 */
#define ADXL362_REG_FILTER_CTL      0x2C    /* adxl362_filter_ctl_t, reset 0x13 */
#define ADXL362_REG_POWER_CTL       0x2D    /* adxl362_power_ctl_t */
#define ADXL362_REG_SELF_TEST       0x2E    /* bit 0 = ST */

/* --- Bitfields --- */

/* STATUS (0x0B), reset 0x40 */
typedef enum {
    ADXL362_STATUS_DATA_READY       = 0x01,
    ADXL362_STATUS_FIFO_READY       = 0x02,
    ADXL362_STATUS_FIFO_WATER_MARK  = 0x04,
    ADXL362_STATUS_FIFO_OVER_RUN    = 0x08,
    ADXL362_STATUS_ACT              = 0x10,
    ADXL362_STATUS_INACT            = 0x20,
    ADXL362_STATUS_AWAKE            = 0x40,
    ADXL362_STATUS_ERR_USER_REGS    = 0x80,     /* SEU in a config register; soft reset */
} adxl362_status_t;

/* ACT_INACT_CTL (0x27) */
typedef enum {
    ADXL362_ACT_EN                  = 0x01,
    ADXL362_ACT_REF                 = 0x02,     /* referenced: change from start, ignores gravity */
    ADXL362_INACT_EN                = 0x04,
    ADXL362_INACT_REF               = 0x08,
    ADXL362_LINKLOOP_MASK           = 0x30,
    ADXL362_LINKLOOP_DEFAULT        = 0x00,     /* both enabled, host clears via STATUS */
    ADXL362_LINKLOOP_LINKED         = 0x10,     /* one at a time, host clears */
    ADXL362_LINKLOOP_LOOP           = 0x30,     /* one at a time, cleared internally */
} adxl362_act_inact_ctl_t;

/* FIFO_CONTROL (0x28) */
typedef enum {
    ADXL362_FIFO_MODE_MASK          = 0x03,
    ADXL362_FIFO_MODE_OFF           = 0x00,
    ADXL362_FIFO_MODE_OLDEST        = 0x01,
    ADXL362_FIFO_MODE_STREAM        = 0x02,
    ADXL362_FIFO_MODE_TRIGGERED     = 0x03,
    ADXL362_FIFO_TEMP               = 0x04,     /* store temperature with X/Y/Z */
    ADXL362_FIFO_AH                 = 0x08,     /* bit 8 of the FIFO_SAMPLES watermark */
} adxl362_fifo_control_t;

/* INTMAP1 (0x2A) / INTMAP2 (0x2B) */
typedef enum {
    ADXL362_INT_DATA_READY          = 0x01,
    ADXL362_INT_FIFO_READY          = 0x02,
    ADXL362_INT_FIFO_WATER_MARK     = 0x04,
    ADXL362_INT_FIFO_OVER_RUN       = 0x08,
    ADXL362_INT_ACT                 = 0x10,
    ADXL362_INT_INACT               = 0x20,
    ADXL362_INT_AWAKE               = 0x40,
    ADXL362_INT_LOW                 = 0x80,     /* active-low pin; default is active high */
} adxl362_intmap_t;

/* FILTER_CTL (0x2C), reset 0x13: 100 Hz, quarter bandwidth, +/-2 g */
typedef enum {
    ADXL362_ODR_MASK                = 0x07,
    ADXL362_ODR_12_5_HZ             = 0x00,
    ADXL362_ODR_25_HZ               = 0x01,
    ADXL362_ODR_50_HZ               = 0x02,
    ADXL362_ODR_100_HZ              = 0x03,
    ADXL362_ODR_200_HZ              = 0x04,
    ADXL362_ODR_400_HZ              = 0x05,
    ADXL362_EXT_SAMPLE              = 0x08,     /* INT2 triggers conversions */
    ADXL362_HALF_BW                 = 0x10,     /* filter at ODR/4 instead of ODR/2 */
    ADXL362_RANGE_MASK              = 0xC0,
    ADXL362_RANGE_2G                = 0x00,     /* 1 mg/LSB */
    ADXL362_RANGE_4G                = 0x40,     /* 2 mg/LSB */
    ADXL362_RANGE_8G                = 0x80,     /* 4 mg/LSB */
} adxl362_filter_ctl_t;

/* POWER_CTL (0x2D) */
typedef enum {
    ADXL362_MEASURE_MASK            = 0x03,
    ADXL362_MEASURE_STANDBY         = 0x00,
    ADXL362_MEASURE_ON              = 0x02,
    ADXL362_AUTOSLEEP               = 0x04,     /* linked or loop mode only */
    ADXL362_WAKEUP                  = 0x08,     /* wake-up mode, ~6 Hz, ~270 nA */
    ADXL362_LOW_NOISE_MASK          = 0x30,
    ADXL362_LOW_NOISE_NORMAL        = 0x00,
    ADXL362_LOW_NOISE_LOW           = 0x10,
    ADXL362_LOW_NOISE_ULTRA         = 0x20,
    ADXL362_EXT_CLK                 = 0x40,
} adxl362_power_ctl_t;

/* --- Types --- */

typedef struct {
    uint8_t devid_ad;       /* 0xAD */
    uint8_t devid_mst;      /* 0x1D */
    uint8_t part_id;        /* 0xF2 */
    uint8_t rev_id;
} adxl362_id_s;

typedef struct adxl362_s adxl362_s;

/* --- API --- */

/* Bind to spi, soft reset, check the ID registers. -ENODEV on an ID
 * mismatch; the instance is still bound, so adxl362_read_id() works for
 * a diagnostic print. */
int32_t adxl362_init(adxl362_s *dev, hal_spi_s *spi);

/* The generic accelerometer interface for this instance */
hal_accel_s *adxl362_accel(adxl362_s *dev);

/* Raw register access */
int32_t adxl362_read_reg(adxl362_s *dev, uint8_t addr, uint8_t *val);
int32_t adxl362_write_reg(adxl362_s *dev, uint8_t addr, uint8_t val);

/* The four ID registers, for the CLI and bring-up */
int32_t adxl362_read_id(adxl362_s *dev, adxl362_id_s *id);

/* Read STATUS (adxl362_status_t bits). Reading clears a latched activity
 * interrupt, which releases INT1. */
int32_t adxl362_read_status(adxl362_s *dev, uint8_t *status);

/* The hal_accel_s functions, for callers that want the concrete part:
 * start/stop measurement, one sample in mg (+/-2 g), and wake-on-motion
 * (referenced activity on INT1 in wake-up mode, ~270 nA). arm_wake takes
 * ~400 ms: it lets the reference settle, then clears anything latched. */
int32_t adxl362_start(adxl362_s *dev);
int32_t adxl362_stop(adxl362_s *dev);
int32_t adxl362_read_xyz(adxl362_s *dev, hal_accel_sample_s *s);
int32_t adxl362_arm_wake(adxl362_s *dev, uint16_t thresh_mg);

/* ---------------------------------------------------------------------
 * Internal: allocate one, but don't touch the fields.
 * --------------------------------------------------------------------- */

struct adxl362_s {
    hal_accel_s accel;      /* first, so a hal_accel_s * is an adxl362_s * */
    hal_spi_s  *spi;
};

#ifdef __cplusplus
}
#endif

#endif /* ADXL362_H */
