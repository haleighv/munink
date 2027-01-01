/*
 * test_tmp1075.c
 *
 * TMP1075 driver against a fake part with 16-bit registers.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#include "unity.h"
#include "tmp1075.h"
#include "fake_i2c.h"
#include "fake_time.h"

static fake_i2c_s      bus;
static fake_i2c_part_s part;
static tmp1075_s       dev;

void setUp(void)
{
    fake_time_reset();
    fake_i2c_init(&bus);
    fake_i2c_add(&bus, &part, TMP1075_ADDR_GND, true);
    part.words[TMP1075_REG_DEVICE_ID] = TMP1075_DEVICE_ID;
    part.words[TMP1075_REG_CONFIG] = 0x00FF;
    part.words[TMP1075_REG_LOW_LIMIT] = 0x4B00;
    part.words[TMP1075_REG_HIGH_LIMIT] = 0x5000;
    TEST_ASSERT_EQUAL_INT32(0, tmp1075_init(&dev, &bus.hal, TMP1075_ADDR_GND));
}

void tearDown(void) {}

static void test_init_checks_id(void)
{
    part.words[TMP1075_REG_DEVICE_ID] = 0x1234;
    TEST_ASSERT_EQUAL_INT32(-ENODEV, tmp1075_init(&dev, &bus.hal, TMP1075_ADDR_GND));
    TEST_ASSERT_EQUAL_INT32(-EIO, tmp1075_init(&dev, &bus.hal, 0x49));     /* nobody there */
}

static void test_conversions(void)
{
    TEST_ASSERT_EQUAL_INT32(25000, tmp1075_raw_to_mc(0x1900));
    TEST_ASSERT_EQUAL_INT32(-1000, tmp1075_raw_to_mc(0xFF00));
    TEST_ASSERT_EQUAL_INT32(62, tmp1075_raw_to_mc(0x0010));
    TEST_ASSERT_EQUAL_HEX16(0x1900, tmp1075_mc_to_raw(25000));
    TEST_ASSERT_EQUAL_HEX16(0xFF00, tmp1075_mc_to_raw(-1000));
    TEST_ASSERT_EQUAL_HEX16(0x7FF0, tmp1075_mc_to_raw(200000));            /* clamps */
}

static void test_read(void)
{
    part.words[TMP1075_REG_TEMP] = 0x1480;      /* 20.5 C */
    int32_t mc;
    TEST_ASSERT_EQUAL_INT32(0, tmp1075_read_mc(&dev, &mc));
    TEST_ASSERT_EQUAL_INT32(20500, mc);
}

static void test_continuous_and_shutdown(void)
{
    TEST_ASSERT_EQUAL_INT32(0, tmp1075_set_continuous(&dev, TMP1075_RATE_220MS));
    TEST_ASSERT_EQUAL_HEX16(0x60FF, part.words[TMP1075_REG_CONFIG]);
    TEST_ASSERT_EQUAL_INT32(0, tmp1075_shutdown(&dev));
    TEST_ASSERT_EQUAL_HEX16(0x61FF, part.words[TMP1075_REG_CONFIG]);
}

static void test_one_shot_waits_for_the_conversion(void)
{
    part.words[TMP1075_REG_TEMP] = 0x1900;
    int32_t mc;
    TEST_ASSERT_EQUAL_INT32(0, tmp1075_one_shot_mc(&dev, &mc));
    TEST_ASSERT_EQUAL_HEX16(0x81FF, part.words[TMP1075_REG_CONFIG]);
    TEST_ASSERT_TRUE(fake_time_delayed_ms() >= 28);
    TEST_ASSERT_EQUAL_INT32(25000, mc);
}

static void test_limits(void)
{
    TEST_ASSERT_EQUAL_INT32(0, tmp1075_set_limits(&dev, 30000, 35500));
    int32_t lo, hi;
    TEST_ASSERT_EQUAL_INT32(0, tmp1075_get_limits(&dev, &lo, &hi));
    TEST_ASSERT_EQUAL_INT32(30000, lo);
    TEST_ASSERT_EQUAL_INT32(35500, hi);
    TEST_ASSERT_EQUAL_INT32(-EINVAL, tmp1075_set_limits(&dev, 40000, 30000));
}

static void test_alert_config(void)
{
    TEST_ASSERT_EQUAL_INT32(0, tmp1075_set_alert(&dev, TMP1075_ALERT_INTERRUPT, true, 4));
    TEST_ASSERT_EQUAL_HEX16(0x1000 | 0x0400 | 0x0200 | 0x00FF, part.words[TMP1075_REG_CONFIG]);
    TEST_ASSERT_EQUAL_INT32(-EINVAL, tmp1075_set_alert(&dev, TMP1075_ALERT_COMPARATOR, false, 3));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_init_checks_id);
    RUN_TEST(test_conversions);
    RUN_TEST(test_read);
    RUN_TEST(test_continuous_and_shutdown);
    RUN_TEST(test_one_shot_waits_for_the_conversion);
    RUN_TEST(test_limits);
    RUN_TEST(test_alert_config);
    return UNITY_END();
}
