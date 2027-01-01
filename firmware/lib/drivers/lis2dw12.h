/*
 * lis2dw12.h
 *
 * Driver for the ST LIS2DW12 3-axis accelerometer over I2C: measurement
 * in every power mode and range, temperature, self-test, user offsets,
 * FIFO, and the embedded functions (wake-up, activity/inactivity,
 * free-fall, single and double tap, 6D/4D orientation) routed to INT1 or
 * INT2. Also implements hal_accel_s, which the app uses for shake
 * detection and wake from deep sleep.
 * Portable: talks only through hal_i2c_s and hal_time.
 *
 * Usage:
 *     static lis2dw12_s acc;
 *     lis2dw12_init(&acc, i2c, LIS2DW12_ADDR_SA0_HIGH);
 *     lis2dw12_config_s cfg = LIS2DW12_CONFIG_DEFAULT;   // 50 Hz, HP, +/-4 g
 *     lis2dw12_configure(&acc, &cfg);
 *     int16_t mg[3];
 *     lis2dw12_read_mg(&acc, mg);
 *
 * Notes:
 * - Low-power mode 1 is 12-bit; every other mode is 14-bit. Readings are
 *   scaled to mg for the configured mode and range.
 * - Embedded functions need lis2dw12_enable_functions(true), and their
 *   interrupts need routing to a pin. Reading the source registers
 *   (lis2dw12_read_events) clears latched interrupts.
 * - hal_accel arm_wake() sets up 12.5 Hz low-power mode 1, +/-2 g, and
 *   the wake-up interrupt on INT1 (push-pull, active high, latched).
 * - Register values from the LIS2DW12 datasheet (DocID 028070) and AN5038.
 * - Returns 0 or a negative errno. -ENODEV: WHO_AM_I didn't match.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#ifndef LIS2DW12_H
#define LIS2DW12_H

#include <stdbool.h>
#include <stdint.h>
#include "hal_accel.h"
#include "hal_i2c.h"

#ifdef __cplusplus
extern "C" {
#endif

#define LIS2DW12_ADDR_SA0_LOW   0x18
#define LIS2DW12_ADDR_SA0_HIGH  0x19
#define LIS2DW12_WHO_AM_I_VAL   0x44

/* Registers */
#define LIS2DW12_REG_OUT_T_L        0x0D
#define LIS2DW12_REG_OUT_T_H        0x0E
#define LIS2DW12_REG_WHO_AM_I       0x0F
#define LIS2DW12_REG_CTRL1          0x20
#define LIS2DW12_REG_CTRL2          0x21
#define LIS2DW12_REG_CTRL3          0x22
#define LIS2DW12_REG_CTRL4_INT1     0x23
#define LIS2DW12_REG_CTRL5_INT2     0x24
#define LIS2DW12_REG_CTRL6          0x25
#define LIS2DW12_REG_OUT_T          0x26
#define LIS2DW12_REG_STATUS         0x27
#define LIS2DW12_REG_OUT_X_L        0x28
#define LIS2DW12_REG_FIFO_CTRL      0x2E
#define LIS2DW12_REG_FIFO_SAMPLES   0x2F
#define LIS2DW12_REG_TAP_THS_X      0x30
#define LIS2DW12_REG_TAP_THS_Y      0x31
#define LIS2DW12_REG_TAP_THS_Z      0x32
#define LIS2DW12_REG_INT_DUR        0x33
#define LIS2DW12_REG_WAKE_UP_THS    0x34
#define LIS2DW12_REG_WAKE_UP_DUR    0x35
#define LIS2DW12_REG_FREE_FALL      0x36
#define LIS2DW12_REG_STATUS_DUP     0x37
#define LIS2DW12_REG_WAKE_UP_SRC    0x38
#define LIS2DW12_REG_TAP_SRC        0x39
#define LIS2DW12_REG_SIXD_SRC       0x3A
#define LIS2DW12_REG_ALL_INT_SRC    0x3B
#define LIS2DW12_REG_X_OFS_USR      0x3C
#define LIS2DW12_REG_Y_OFS_USR      0x3D
#define LIS2DW12_REG_Z_OFS_USR      0x3E
#define LIS2DW12_REG_CTRL7          0x3F

typedef enum {
    LIS2DW12_ODR_OFF = 0,
    LIS2DW12_ODR_1_6HZ,     /* low-power modes; 12.5 Hz in high-performance */
    LIS2DW12_ODR_12_5HZ,
    LIS2DW12_ODR_25HZ,
    LIS2DW12_ODR_50HZ,
    LIS2DW12_ODR_100HZ,
    LIS2DW12_ODR_200HZ,
    LIS2DW12_ODR_400HZ,     /* high-performance only (200 Hz in low-power) */
    LIS2DW12_ODR_800HZ,     /* high-performance only */
    LIS2DW12_ODR_1600HZ,    /* high-performance only */
} lis2dw12_odr_t;

typedef enum {
    LIS2DW12_MODE_HIGH_PERFORMANCE = 0,     /* 14-bit */
    LIS2DW12_MODE_LOW_POWER_1,              /* 12-bit, lowest current */
    LIS2DW12_MODE_LOW_POWER_2,              /* 14-bit, less noise as the number rises */
    LIS2DW12_MODE_LOW_POWER_3,
    LIS2DW12_MODE_LOW_POWER_4,
} lis2dw12_mode_t;

typedef enum {
    LIS2DW12_FS_2G = 0, LIS2DW12_FS_4G, LIS2DW12_FS_8G, LIS2DW12_FS_16G,
} lis2dw12_fs_t;

typedef enum {
    LIS2DW12_BW_ODR_2 = 0, LIS2DW12_BW_ODR_4, LIS2DW12_BW_ODR_10, LIS2DW12_BW_ODR_20,
} lis2dw12_bandwidth_t;

typedef struct {
    lis2dw12_odr_t       odr;
    lis2dw12_mode_t      mode;
    lis2dw12_fs_t        fs;
    lis2dw12_bandwidth_t bandwidth;     /* low-pass, or the high-pass cutoff */
    bool                 low_noise;     /* lower noise, a little more current */
    bool                 high_pass;     /* output (and FIFO) through the high-pass filter */
} lis2dw12_config_s;

#define LIS2DW12_CONFIG_DEFAULT \
    { LIS2DW12_ODR_50HZ, LIS2DW12_MODE_HIGH_PERFORMANCE, LIS2DW12_FS_4G, LIS2DW12_BW_ODR_2, false, false }

/* Interrupt routing. INT1 sources (CTRL4_INT1_PAD_CTRL): */
#define LIS2DW12_INT1_DATA_READY    0x01
#define LIS2DW12_INT1_FIFO_THRESH   0x02
#define LIS2DW12_INT1_FIFO_FULL     0x04
#define LIS2DW12_INT1_DOUBLE_TAP    0x08
#define LIS2DW12_INT1_FREE_FALL     0x10
#define LIS2DW12_INT1_WAKE_UP       0x20
#define LIS2DW12_INT1_SINGLE_TAP    0x40
#define LIS2DW12_INT1_ORIENTATION   0x80
/* INT2 sources (CTRL5_INT2_PAD_CTRL): */
#define LIS2DW12_INT2_DATA_READY    0x01
#define LIS2DW12_INT2_FIFO_THRESH   0x02
#define LIS2DW12_INT2_FIFO_FULL     0x04
#define LIS2DW12_INT2_FIFO_OVERRUN  0x08
#define LIS2DW12_INT2_TEMP_READY    0x10
#define LIS2DW12_INT2_BOOT          0x20
#define LIS2DW12_INT2_SLEEP_CHANGE  0x40
#define LIS2DW12_INT2_SLEEP_STATE   0x80

typedef enum {
    LIS2DW12_FIFO_BYPASS = 0,               /* off */
    LIS2DW12_FIFO_FIFO = 1,                 /* fill, then stop */
    LIS2DW12_FIFO_CONTINUOUS_TO_FIFO = 3,   /* continuous until an event, then fill */
    LIS2DW12_FIFO_BYPASS_TO_CONTINUOUS = 4, /* off until an event, then continuous */
    LIS2DW12_FIFO_CONTINUOUS = 6,           /* ring buffer, newest 32 */
} lis2dw12_fifo_mode_t;

#define LIS2DW12_FIFO_DEPTH 32

typedef struct {
    uint8_t count;              /* samples waiting, 0 to 32 */
    bool    threshold;          /* count reached the threshold */
    bool    overrun;            /* at least one sample was overwritten */
} lis2dw12_fifo_status_s;

/* Tap axes */
#define LIS2DW12_TAP_X  0x04
#define LIS2DW12_TAP_Y  0x02
#define LIS2DW12_TAP_Z  0x01

typedef struct {
    uint8_t  axes;              /* LIS2DW12_TAP_* */
    uint16_t threshold_mg[3];   /* x, y, z; steps of FS/32 */
    uint8_t  priority;          /* axis order, 0 to 7 (see AN5038) */
    uint8_t  shock;             /* 0 to 3: max tap length, 4/ODR (0) or 8/ODR per step */
    uint8_t  quiet;             /* 0 to 3: quiet after a tap, 2/ODR (0) or 4/ODR per step */
    uint8_t  latency;           /* 0 to 15: max gap in a double tap, 16/ODR (0) or 32/ODR per step */
    bool     double_tap;        /* detect single and double (false: single only) */
} lis2dw12_tap_s;

typedef enum {
    LIS2DW12_6D_80_DEG = 0, LIS2DW12_6D_70_DEG, LIS2DW12_6D_60_DEG, LIS2DW12_6D_50_DEG,
} lis2dw12_6d_threshold_t;

/* Orientation bits (which axis is past the threshold, and which way) */
#define LIS2DW12_6D_XL  0x01
#define LIS2DW12_6D_XH  0x02
#define LIS2DW12_6D_YL  0x04
#define LIS2DW12_6D_YH  0x08
#define LIS2DW12_6D_ZL  0x10
#define LIS2DW12_6D_ZH  0x20

typedef struct {
    bool    wake_up;
    uint8_t wake_axes;          /* LIS2DW12_TAP_* bits: which axes passed */
    bool    free_fall;
    bool    sleep;              /* inactive now */
    bool    sleep_change;       /* changed between active and inactive */
    bool    single_tap;
    bool    double_tap;
    uint8_t tap_axes;           /* LIS2DW12_TAP_* bits */
    bool    tap_negative;       /* tap was in the negative direction */
    bool    orientation_change;
    uint8_t orientation;        /* LIS2DW12_6D_* bits */
} lis2dw12_events_s;

typedef struct lis2dw12_s lis2dw12_s;

/* Check WHO_AM_I, soft reset, block data update and auto-increment on.
 * Leaves the part powered down. */
int32_t lis2dw12_init(lis2dw12_s *dev, hal_i2c_s *bus, uint8_t addr);
int32_t lis2dw12_soft_reset(lis2dw12_s *dev);
int32_t lis2dw12_reboot(lis2dw12_s *dev);       /* reload trimming from its memory */

/* Measurement */
int32_t lis2dw12_configure(lis2dw12_s *dev, const lis2dw12_config_s *cfg);
int32_t lis2dw12_get_config(lis2dw12_s *dev, lis2dw12_config_s *cfg);
int32_t lis2dw12_power_down(lis2dw12_s *dev);
int32_t lis2dw12_data_ready(lis2dw12_s *dev, bool *ready);
int32_t lis2dw12_read_raw(lis2dw12_s *dev, int16_t raw[3]);       /* left-justified 16-bit */
int32_t lis2dw12_read_mg(lis2dw12_s *dev, int16_t mg[3]);
int32_t lis2dw12_wait_read_mg(lis2dw12_s *dev, int16_t mg[3], uint32_t timeout_ms);
uint32_t lis2dw12_ug_per_lsb(const lis2dw12_config_s *cfg);        /* sensitivity */

/* Die temperature, 12-bit, in millidegrees C (rough: for trends) */
int32_t lis2dw12_read_temperature_mc(lis2dw12_s *dev, int32_t *mc);

/* Built-in self-test: fills the per-axis deflection in mg (passes at 70
 * to 1500 mg). Leaves the part measuring at 50 Hz, +/-4 g. */
int32_t lis2dw12_self_test(lis2dw12_s *dev, int16_t delta_mg[3]);

/* User offsets, in mg (+/-124 mg in 0.977 mg steps, or +/-1984 mg in
 * 15.6 mg steps, picked automatically), subtracted from the output
 * and/or the wake-up comparison */
int32_t lis2dw12_set_offsets_mg(lis2dw12_s *dev, const int16_t mg[3], bool on_output, bool on_wake_up);

/* Interrupt pins */
int32_t lis2dw12_set_interrupt_pins(lis2dw12_s *dev, bool push_pull, bool active_high, bool latched,
                                    bool data_ready_pulsed, bool int2_on_int1);
int32_t lis2dw12_route_int1(lis2dw12_s *dev, uint8_t sources);     /* LIS2DW12_INT1_* */
int32_t lis2dw12_route_int2(lis2dw12_s *dev, uint8_t sources);     /* LIS2DW12_INT2_* */
/* Master switch for the embedded functions (wake, tap, free-fall, 6D, sleep) */
int32_t lis2dw12_enable_functions(lis2dw12_s *dev, bool enable);

/* Embedded functions */
int32_t lis2dw12_set_wake_up(lis2dw12_s *dev, uint16_t threshold_mg, uint8_t duration_samples);  /* 0 to 3 */
/* Activity/inactivity: after sleep_duration (0: 16/ODR, n: n * 512/ODR)
 * below the wake threshold it goes to sleep (at 12.5 Hz, unless
 * stationary, which keeps the ODR and only flags it) */
int32_t lis2dw12_set_inactivity(lis2dw12_s *dev, bool enable, uint8_t sleep_duration, bool stationary);
int32_t lis2dw12_set_free_fall(lis2dw12_s *dev, uint16_t threshold_mg, uint8_t duration_samples); /* 156 to 500 mg; 0 to 63 */
int32_t lis2dw12_set_tap(lis2dw12_s *dev, const lis2dw12_tap_s *tap);
int32_t lis2dw12_set_orientation(lis2dw12_s *dev, lis2dw12_6d_threshold_t threshold, bool four_d, bool low_pass);
/* Reads every source register, which clears latched interrupts */
int32_t lis2dw12_read_events(lis2dw12_s *dev, lis2dw12_events_s *ev);

/* FIFO */
int32_t lis2dw12_set_fifo(lis2dw12_s *dev, lis2dw12_fifo_mode_t mode, uint8_t threshold);   /* 0 to 31 */
int32_t lis2dw12_read_fifo_status(lis2dw12_s *dev, lis2dw12_fifo_status_s *st);
/* Pop up to max samples (mg, xyz each). *got: how many. */
int32_t lis2dw12_read_fifo_mg(lis2dw12_s *dev, int16_t (*mg)[3], uint8_t max, uint8_t *got);

/* hal_accel view, for the app */
hal_accel_s *lis2dw12_accel(lis2dw12_s *dev);

/* Raw access, for the CLI */
int32_t lis2dw12_read_reg(lis2dw12_s *dev, uint8_t reg, uint8_t *val);
int32_t lis2dw12_write_reg(lis2dw12_s *dev, uint8_t reg, uint8_t val);

/* ---------------------------------------------------------------------
 * Internal: allocate one, but don't touch the fields.
 * --------------------------------------------------------------------- */

struct lis2dw12_s {
    hal_accel_s       hal;      /* first, so a hal_accel_s * is a lis2dw12_s * */
    hal_i2c_s        *bus;
    uint8_t           addr;
    lis2dw12_config_s cfg;      /* what the part is set to, for scaling */
};

#ifdef __cplusplus
}
#endif

#endif /* LIS2DW12_H */
