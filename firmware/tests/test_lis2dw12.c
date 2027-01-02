/*
 * test_lis2dw12.c
 *
 * LIS2DW12 driver against a fake register file with auto-increment.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#include "unity.h"
#include "lis2dw12.h"
#include "fake_i2c.h"
#include "fake_time.h"

static fake_i2c_s      bus;
static fake_i2c_part_s part;
static lis2dw12_s      dev;

/* Soft reset self-clears, like the real part */
static void on_write(fake_i2c_part_s *p, uint8_t reg)
{
    if (reg == LIS2DW12_REG_CTRL2) {
        p->regs[reg] &= (uint8_t)~0x40;
    }
}

static void put_xyz(int16_t x, int16_t y, int16_t z)
{
    int16_t v[3] = { x, y, z };
    for (int i = 0; i < 3; i++) {
        part.regs[LIS2DW12_REG_OUT_X_L + 2 * i] = (uint8_t)v[i];
        part.regs[LIS2DW12_REG_OUT_X_L + 2 * i + 1] = (uint8_t)((uint16_t)v[i] >> 8);
    }
}

void setUp(void)
{
    fake_time_reset();
    fake_i2c_init(&bus);
    fake_i2c_add(&bus, &part, LIS2DW12_ADDR_SA0_HIGH, false);
    part.on_write = on_write;
    part.regs[LIS2DW12_REG_WHO_AM_I] = LIS2DW12_WHO_AM_I_VAL;
    part.regs[LIS2DW12_REG_STATUS] = 0x01;      /* data ready */
    TEST_ASSERT_EQUAL_INT32(0, lis2dw12_init(&dev, &bus.hal, LIS2DW12_ADDR_SA0_HIGH));
}

void tearDown(void) {}

static void test_init(void)
{
    TEST_ASSERT_EQUAL_HEX8(0x0C, part.regs[LIS2DW12_REG_CTRL2]);   /* BDU + auto-increment */
    part.regs[LIS2DW12_REG_WHO_AM_I] = 0x33;
    TEST_ASSERT_EQUAL_INT32(-ENODEV, lis2dw12_init(&dev, &bus.hal, LIS2DW12_ADDR_SA0_HIGH));
}

static void test_configure_modes(void)
{
    lis2dw12_config_s c = LIS2DW12_CONFIG_DEFAULT;
    TEST_ASSERT_EQUAL_INT32(0, lis2dw12_configure(&dev, &c));
    TEST_ASSERT_EQUAL_HEX8(0x44, part.regs[LIS2DW12_REG_CTRL1]);
    TEST_ASSERT_EQUAL_HEX8(0x10, part.regs[LIS2DW12_REG_CTRL6]);

    c = (lis2dw12_config_s){ LIS2DW12_ODR_12_5HZ, LIS2DW12_MODE_LOW_POWER_1, LIS2DW12_FS_2G,
                             LIS2DW12_BW_ODR_4, true, true };
    TEST_ASSERT_EQUAL_INT32(0, lis2dw12_configure(&dev, &c));
    TEST_ASSERT_EQUAL_HEX8(0x20, part.regs[LIS2DW12_REG_CTRL1]);
    TEST_ASSERT_EQUAL_HEX8(0x40 | 0x08 | 0x04, part.regs[LIS2DW12_REG_CTRL6]);

    c.mode = LIS2DW12_MODE_LOW_POWER_4;
    TEST_ASSERT_EQUAL_INT32(0, lis2dw12_configure(&dev, &c));
    TEST_ASSERT_EQUAL_HEX8(0x23, part.regs[LIS2DW12_REG_CTRL1]);

    c.odr = LIS2DW12_ODR_400HZ;                 /* not in low-power */
    TEST_ASSERT_EQUAL_INT32(-EINVAL, lis2dw12_configure(&dev, &c));
}

static void test_scaling(void)
{
    lis2dw12_config_s c = LIS2DW12_CONFIG_DEFAULT;      /* 14-bit, +/-4 g */
    TEST_ASSERT_EQUAL_INT32(0, lis2dw12_configure(&dev, &c));
    put_xyz(0x4000, -0x4000, 0);
    int16_t mg[3];
    TEST_ASSERT_EQUAL_INT32(0, lis2dw12_read_mg(&dev, mg));
    TEST_ASSERT_EQUAL_INT16(1998, mg[0]);               /* 4096 * 0.488 */
    TEST_ASSERT_EQUAL_INT16(-1998, mg[1]);

    c = (lis2dw12_config_s){ LIS2DW12_ODR_12_5HZ, LIS2DW12_MODE_LOW_POWER_1, LIS2DW12_FS_2G,
                             LIS2DW12_BW_ODR_2, false, false };
    TEST_ASSERT_EQUAL_INT32(0, lis2dw12_configure(&dev, &c));
    put_xyz(0x4000, 0, 0);                              /* 12-bit: 1024 * 0.976 */
    TEST_ASSERT_EQUAL_INT32(0, lis2dw12_read_mg(&dev, mg));
    TEST_ASSERT_EQUAL_INT16(999, mg[0]);
}

static void test_temperature(void)
{
    int32_t mc;
    part.regs[LIS2DW12_REG_OUT_T_L] = 0x00;
    part.regs[LIS2DW12_REG_OUT_T_H] = 0x01;             /* 256 >> 4 = 16 LSB = 1 C */
    TEST_ASSERT_EQUAL_INT32(0, lis2dw12_read_temperature_mc(&dev, &mc));
    TEST_ASSERT_EQUAL_INT32(26000, mc);
}

static void test_wake_up_threshold_scales_with_range(void)
{
    lis2dw12_config_s c = { LIS2DW12_ODR_12_5HZ, LIS2DW12_MODE_LOW_POWER_1, LIS2DW12_FS_2G,
                            LIS2DW12_BW_ODR_2, false, false };
    TEST_ASSERT_EQUAL_INT32(0, lis2dw12_configure(&dev, &c));
    TEST_ASSERT_EQUAL_INT32(0, lis2dw12_set_wake_up(&dev, 150, 2));
    TEST_ASSERT_EQUAL_HEX8(5, part.regs[LIS2DW12_REG_WAKE_UP_THS] & 0x3F);    /* 31.25 mg steps */
    TEST_ASSERT_EQUAL_HEX8(2 << 5, part.regs[LIS2DW12_REG_WAKE_UP_DUR] & 0x60);
    c.fs = LIS2DW12_FS_8G;
    TEST_ASSERT_EQUAL_INT32(0, lis2dw12_configure(&dev, &c));
    TEST_ASSERT_EQUAL_INT32(0, lis2dw12_set_wake_up(&dev, 1000, 0));
    TEST_ASSERT_EQUAL_HEX8(8, part.regs[LIS2DW12_REG_WAKE_UP_THS] & 0x3F);    /* 125 mg steps */
}

static void test_tap_setup(void)
{
    lis2dw12_tap_s t = { LIS2DW12_TAP_Z, { 500, 500, 750 }, 3, 2, 1, 7, true };
    lis2dw12_config_s c = LIS2DW12_CONFIG_DEFAULT;      /* +/-4 g: 125 mg steps */
    TEST_ASSERT_EQUAL_INT32(0, lis2dw12_configure(&dev, &c));
    TEST_ASSERT_EQUAL_INT32(0, lis2dw12_set_tap(&dev, &t));
    TEST_ASSERT_EQUAL_HEX8(4, part.regs[LIS2DW12_REG_TAP_THS_X] & 0x1F);
    TEST_ASSERT_EQUAL_HEX8((3 << 5) | 4, part.regs[LIS2DW12_REG_TAP_THS_Y]);
    TEST_ASSERT_EQUAL_HEX8((1 << 5) | 6, part.regs[LIS2DW12_REG_TAP_THS_Z]);
    TEST_ASSERT_EQUAL_HEX8((7 << 4) | (1 << 2) | 2, part.regs[LIS2DW12_REG_INT_DUR]);
    TEST_ASSERT_BITS_HIGH(0x80, part.regs[LIS2DW12_REG_WAKE_UP_THS]);
}

static void test_free_fall_nearest_threshold(void)
{
    TEST_ASSERT_EQUAL_INT32(0, lis2dw12_set_free_fall(&dev, 320, 40));
    TEST_ASSERT_EQUAL_HEX8(((40 & 0x1F) << 3) | 3, part.regs[LIS2DW12_REG_FREE_FALL]);
    TEST_ASSERT_BITS_HIGH(0x80, part.regs[LIS2DW12_REG_WAKE_UP_DUR]);         /* duration bit 5 */
}

static void test_events_decode(void)
{
    part.regs[LIS2DW12_REG_WAKE_UP_SRC] = 0x08 | 0x01;      /* wake on z */
    part.regs[LIS2DW12_REG_TAP_SRC] = 0x10 | 0x08 | 0x01;   /* double tap, negative, z */
    part.regs[LIS2DW12_REG_SIXD_SRC] = 0x40 | 0x20;         /* orientation change, z high */
    part.regs[LIS2DW12_REG_ALL_INT_SRC] = 0x20;
    lis2dw12_events_s ev;
    TEST_ASSERT_EQUAL_INT32(0, lis2dw12_read_events(&dev, &ev));
    TEST_ASSERT_TRUE(ev.wake_up);
    TEST_ASSERT_EQUAL_HEX8(LIS2DW12_TAP_Z, ev.wake_axes);
    TEST_ASSERT_TRUE(ev.double_tap);
    TEST_ASSERT_TRUE(ev.tap_negative);
    TEST_ASSERT_TRUE(ev.orientation_change);
    TEST_ASSERT_EQUAL_HEX8(LIS2DW12_6D_ZH, ev.orientation);
    TEST_ASSERT_TRUE(ev.sleep_change);
    TEST_ASSERT_FALSE(ev.free_fall);
}

static void test_fifo(void)
{
    TEST_ASSERT_EQUAL_INT32(0, lis2dw12_set_fifo(&dev, LIS2DW12_FIFO_CONTINUOUS, 16));
    TEST_ASSERT_EQUAL_HEX8((6 << 5) | 16, part.regs[LIS2DW12_REG_FIFO_CTRL]);
    part.regs[LIS2DW12_REG_FIFO_SAMPLES] = 0x80 | 0x40 | 20;
    lis2dw12_fifo_status_s st;
    TEST_ASSERT_EQUAL_INT32(0, lis2dw12_read_fifo_status(&dev, &st));
    TEST_ASSERT_EQUAL_UINT8(20, st.count);
    TEST_ASSERT_TRUE(st.threshold);
    TEST_ASSERT_TRUE(st.overrun);
    int16_t buf[8][3];
    uint8_t got;
    TEST_ASSERT_EQUAL_INT32(0, lis2dw12_read_fifo_mg(&dev, buf, 8, &got));
    TEST_ASSERT_EQUAL_UINT8(8, got);
}

static void test_offsets_pick_the_weight(void)
{
    int16_t fine[3] = { 50, -50, 0 };
    TEST_ASSERT_EQUAL_INT32(0, lis2dw12_set_offsets_mg(&dev, fine, true, false));
    TEST_ASSERT_EQUAL_HEX8(51, part.regs[LIS2DW12_REG_X_OFS_USR]);
    TEST_ASSERT_EQUAL_HEX8(0x10, part.regs[LIS2DW12_REG_CTRL7] & 0x1C);
    int16_t coarse[3] = { 500, 0, 0 };
    TEST_ASSERT_EQUAL_INT32(0, lis2dw12_set_offsets_mg(&dev, coarse, true, true));
    TEST_ASSERT_EQUAL_HEX8(32, part.regs[LIS2DW12_REG_X_OFS_USR]);
    TEST_ASSERT_EQUAL_HEX8(0x1C, part.regs[LIS2DW12_REG_CTRL7] & 0x1C);
}

static void test_hal_arm_wake(void)
{
    hal_accel_s *a = lis2dw12_accel(&dev);
    TEST_ASSERT_EQUAL_INT32(0, hal_accel_arm_wake(a, 150));
    TEST_ASSERT_EQUAL_HEX8(0x20, part.regs[LIS2DW12_REG_CTRL1]);            /* 12.5 Hz LP1 */
    TEST_ASSERT_EQUAL_HEX8(LIS2DW12_INT1_WAKE_UP, part.regs[LIS2DW12_REG_CTRL4_INT1]);
    TEST_ASSERT_BITS_HIGH(0x20, part.regs[LIS2DW12_REG_CTRL7]);             /* functions on */
    TEST_ASSERT_EQUAL_HEX8(0x10, part.regs[LIS2DW12_REG_CTRL3] & 0x38);     /* latched, PP, high */
    part.regs[LIS2DW12_REG_WAKE_UP_SRC] = 0x08;
    bool motion = false;
    TEST_ASSERT_EQUAL_INT32(0, hal_accel_ack_wake(a, &motion));
    TEST_ASSERT_TRUE(motion);
}

static void test_hal_read(void)
{
    hal_accel_s *a = lis2dw12_accel(&dev);
    TEST_ASSERT_EQUAL_INT32(0, hal_accel_start(a));
    put_xyz(0, 0, 0x4000);
    hal_accel_sample_s s;
    TEST_ASSERT_EQUAL_INT32(0, hal_accel_read(a, &s));
    TEST_ASSERT_EQUAL_INT16(1998, s.z_mg);
    /* Another reader took the new-data flag: still returns the latest sample */
    part.regs[LIS2DW12_REG_STATUS] = 0;
    put_xyz(0, 0x2000, 0x4000);
    TEST_ASSERT_EQUAL_INT32(0, hal_accel_read(a, &s));
    TEST_ASSERT_EQUAL_INT16(999, s.y_mg);
    TEST_ASSERT_TRUE(fake_time_delayed_ms() >= 40);     /* waited two 20 ms periods first */
    /* Powered down: nothing to read */
    TEST_ASSERT_EQUAL_INT32(0, hal_accel_stop(a));
    TEST_ASSERT_EQUAL_INT32(-ENODATA, hal_accel_read(a, &s));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_init);
    RUN_TEST(test_configure_modes);
    RUN_TEST(test_scaling);
    RUN_TEST(test_temperature);
    RUN_TEST(test_wake_up_threshold_scales_with_range);
    RUN_TEST(test_tap_setup);
    RUN_TEST(test_free_fall_nearest_threshold);
    RUN_TEST(test_events_decode);
    RUN_TEST(test_fifo);
    RUN_TEST(test_offsets_pick_the_weight);
    RUN_TEST(test_hal_arm_wake);
    RUN_TEST(test_hal_read);
    return UNITY_END();
}
