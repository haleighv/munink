/*
 * test_adxl362.c
 *
 * ADXL362 driver against a fake part: a 64-byte register file behind a
 * hal_spi_s that speaks the ADXL362 read/write commands with address
 * auto-increment.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#include "unity.h"
#include "adxl362.h"
#include "fake_time.h"

#include <string.h>

/* --- Fake part --- */

typedef struct {
    hal_spi_s spi;              /* first: the driver hands us this pointer */
    uint8_t   regs[64];
    int       writes;           /* register writes seen */
    int32_t   fail_with;        /* nonzero: every transfer returns this */
} fake_part_s;

static fake_part_s part;
static adxl362_s   dev;

static int32_t fake_transfer(hal_spi_s *spi, const uint8_t *tx, uint8_t *rx, size_t len)
{
    fake_part_s *p = (fake_part_s *)spi;
    if (p->fail_with != 0) {
        return p->fail_with;
    }
    if (len < 2 || tx == NULL) {
        return -EINVAL;
    }
    uint8_t addr = tx[1];
    for (size_t i = 2; i < len; i++, addr++) {
        if (tx[0] == ADXL362_CMD_READ_REG && rx != NULL) {
            rx[i] = p->regs[addr & 0x3F];
        } else if (tx[0] == ADXL362_CMD_WRITE_REG) {
            p->regs[addr & 0x3F] = tx[i];
            p->writes++;
        }
    }
    return 0;
}

static void part_reset(void)
{
    memset(&part, 0, sizeof(part));
    part.spi.transfer = fake_transfer;
    part.regs[ADXL362_REG_DEVID_AD]  = ADXL362_DEVID_AD;
    part.regs[ADXL362_REG_DEVID_MST] = ADXL362_DEVID_MST;
    part.regs[ADXL362_REG_PART_ID]   = ADXL362_PART_ID;
    part.regs[ADXL362_REG_REV_ID]    = 0x03;
    part.regs[ADXL362_REG_STATUS]    = ADXL362_STATUS_DATA_READY;
}

void setUp(void)
{
    fake_time_reset();
    part_reset();
}

void tearDown(void) {}

/* --- Init --- */

static void test_init_ok_resets_and_checks_id(void)
{
    TEST_ASSERT_EQUAL_INT32(0, adxl362_init(&dev, &part.spi));
    TEST_ASSERT_EQUAL_HEX8(ADXL362_SOFT_RESET, part.regs[ADXL362_REG_SOFT_RESET]);
    TEST_ASSERT_TRUE(fake_time_delayed_ms() >= ADXL362_SOFT_RESET_MS);
}

static void test_init_wrong_part_is_enodev(void)
{
    part.regs[ADXL362_REG_PART_ID] = 0xF7;          /* an ADXL366 */
    TEST_ASSERT_EQUAL_INT32(-ENODEV, adxl362_init(&dev, &part.spi));

    adxl362_id_s id;                                /* still bound, for diagnostics */
    TEST_ASSERT_EQUAL_INT32(0, adxl362_read_id(&dev, &id));
    TEST_ASSERT_EQUAL_HEX8(0xF7, id.part_id);
}

static void test_init_bus_error_passes_through(void)
{
    part.fail_with = -EIO;
    TEST_ASSERT_EQUAL_INT32(-EIO, adxl362_init(&dev, &part.spi));
}

static void test_init_null_args(void)
{
    TEST_ASSERT_EQUAL_INT32(-EINVAL, adxl362_init(NULL, &part.spi));
    TEST_ASSERT_EQUAL_INT32(-EINVAL, adxl362_init(&dev, NULL));
}

static void test_read_id_burst(void)
{
    adxl362_init(&dev, &part.spi);
    adxl362_id_s id;
    TEST_ASSERT_EQUAL_INT32(0, adxl362_read_id(&dev, &id));
    TEST_ASSERT_EQUAL_HEX8(0xAD, id.devid_ad);
    TEST_ASSERT_EQUAL_HEX8(0x1D, id.devid_mst);
    TEST_ASSERT_EQUAL_HEX8(0xF2, id.part_id);
    TEST_ASSERT_EQUAL_HEX8(0x03, id.rev_id);
}

/* --- Measuring, through the generic interface --- */

static void test_start_stop_keep_other_power_bits(void)
{
    adxl362_init(&dev, &part.spi);
    hal_accel_s *acc = adxl362_accel(&dev);
    part.regs[ADXL362_REG_POWER_CTL] = ADXL362_LOW_NOISE_LOW;

    TEST_ASSERT_EQUAL_INT32(0, hal_accel_start(acc));
    TEST_ASSERT_EQUAL_HEX8(ADXL362_LOW_NOISE_LOW | ADXL362_MEASURE_ON, part.regs[ADXL362_REG_POWER_CTL]);

    TEST_ASSERT_EQUAL_INT32(0, hal_accel_stop(acc));
    TEST_ASSERT_EQUAL_HEX8(ADXL362_LOW_NOISE_LOW, part.regs[ADXL362_REG_POWER_CTL]);
}

static void test_read_converts_signed_12_bit(void)
{
    adxl362_init(&dev, &part.spi);
    part.regs[ADXL362_REG_XDATA_L] = 0x18;          /* -1000 = 0xFC18 */
    part.regs[ADXL362_REG_XDATA_H] = 0xFC;
    part.regs[ADXL362_REG_YDATA_L] = 0x05;          /* 5 */
    part.regs[ADXL362_REG_YDATA_H] = 0x00;
    part.regs[ADXL362_REG_ZDATA_L] = 0xE8;          /* 1000 = 0x03E8 */
    part.regs[ADXL362_REG_ZDATA_H] = 0x03;

    hal_accel_sample_s s;
    TEST_ASSERT_EQUAL_INT32(0, hal_accel_read(adxl362_accel(&dev), &s));
    TEST_ASSERT_EQUAL_INT16(-1000, s.x_mg);
    TEST_ASSERT_EQUAL_INT16(5, s.y_mg);
    TEST_ASSERT_EQUAL_INT16(1000, s.z_mg);
}

static void test_read_times_out_without_data_ready(void)
{
    adxl362_init(&dev, &part.spi);
    part.regs[ADXL362_REG_STATUS] = 0;
    hal_accel_sample_s s;
    TEST_ASSERT_EQUAL_INT32(-ETIMEDOUT, hal_accel_read(adxl362_accel(&dev), &s));
}

/* --- Wake on motion --- */

static void test_arm_wake_programs_activity_detector(void)
{
    adxl362_init(&dev, &part.spi);
    fake_time_reset();
    TEST_ASSERT_EQUAL_INT32(0, hal_accel_arm_wake(adxl362_accel(&dev), 500));

    TEST_ASSERT_EQUAL_HEX8(500 & 0xFF, part.regs[ADXL362_REG_THRESH_ACT_L]);
    TEST_ASSERT_EQUAL_HEX8(500 >> 8, part.regs[ADXL362_REG_THRESH_ACT_H]);
    TEST_ASSERT_EQUAL_HEX8(ADXL362_ACT_EN | ADXL362_ACT_REF, part.regs[ADXL362_REG_ACT_INACT_CTL]);
    TEST_ASSERT_EQUAL_HEX8(ADXL362_INT_ACT, part.regs[ADXL362_REG_INTMAP1]);
    TEST_ASSERT_EQUAL_HEX8(ADXL362_WAKEUP | ADXL362_MEASURE_ON, part.regs[ADXL362_REG_POWER_CTL]);
    TEST_ASSERT_TRUE(fake_time_delayed_ms() >= 400);       /* settles before clearing */
}

static void test_arm_wake_clamps_threshold(void)
{
    adxl362_init(&dev, &part.spi);
    TEST_ASSERT_EQUAL_INT32(0, hal_accel_arm_wake(adxl362_accel(&dev), 5000));
    uint16_t t = (uint16_t)(part.regs[ADXL362_REG_THRESH_ACT_H] << 8 | part.regs[ADXL362_REG_THRESH_ACT_L]);
    TEST_ASSERT_EQUAL_UINT16(ADXL362_THRESH_MAX, t);
}

static void test_ack_wake_reports_activity(void)
{
    adxl362_init(&dev, &part.spi);
    bool motion = true;
    part.regs[ADXL362_REG_STATUS] = 0;
    TEST_ASSERT_EQUAL_INT32(0, hal_accel_ack_wake(adxl362_accel(&dev), &motion));
    TEST_ASSERT_FALSE(motion);

    part.regs[ADXL362_REG_STATUS] = ADXL362_STATUS_ACT | ADXL362_STATUS_AWAKE;
    TEST_ASSERT_EQUAL_INT32(0, hal_accel_ack_wake(adxl362_accel(&dev), &motion));
    TEST_ASSERT_TRUE(motion);
}

/* --- The interface wrappers --- */

static void test_interface_guards(void)
{
    hal_accel_s empty = { 0 };
    hal_accel_sample_s s;
    bool motion;
    TEST_ASSERT_EQUAL_INT32(-EINVAL, hal_accel_start(NULL));
    TEST_ASSERT_EQUAL_INT32(-ENOSYS, hal_accel_start(&empty));
    TEST_ASSERT_EQUAL_INT32(-ENOSYS, hal_accel_read(&empty, &s));
    TEST_ASSERT_EQUAL_INT32(-EINVAL, hal_accel_ack_wake(&empty, NULL));
    TEST_ASSERT_EQUAL_INT32(-ENOSYS, hal_accel_ack_wake(&empty, &motion));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_init_ok_resets_and_checks_id);
    RUN_TEST(test_init_wrong_part_is_enodev);
    RUN_TEST(test_init_bus_error_passes_through);
    RUN_TEST(test_init_null_args);
    RUN_TEST(test_read_id_burst);
    RUN_TEST(test_start_stop_keep_other_power_bits);
    RUN_TEST(test_read_converts_signed_12_bit);
    RUN_TEST(test_read_times_out_without_data_ready);
    RUN_TEST(test_arm_wake_programs_activity_detector);
    RUN_TEST(test_arm_wake_clamps_threshold);
    RUN_TEST(test_ack_wake_reports_activity);
    RUN_TEST(test_interface_guards);
    return UNITY_END();
}
