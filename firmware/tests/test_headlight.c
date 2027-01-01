/*
 * test_headlight.c
 *
 * Headlight driver against a fake PWM that records each channel's duty.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#include "unity.h"
#include "headlight.h"

typedef struct {
    hal_pwm_s hal;
    uint16_t  duty[4];
} fake_pwm_s;

static fake_pwm_s  pwm;
static headlight_s hl;

static int32_t fake_set(hal_pwm_s *p, uint8_t ch, uint16_t permille)
{
    if (ch > 3) {
        return -EINVAL;
    }
    ((fake_pwm_s *)p)->duty[ch] = permille;
    return 0;
}

void setUp(void)
{
    pwm.hal.set = fake_set;
    TEST_ASSERT_EQUAL_INT32(0, headlight_init(&hl, &pwm.hal, 0, 1, 2));
}

void tearDown(void) {}

static void test_starts_off(void)
{
    TEST_ASSERT_EQUAL_UINT16(0, pwm.duty[0]);
    TEST_ASSERT_EQUAL_UINT16(0, pwm.duty[1]);
    TEST_ASSERT_EQUAL_UINT16(0, pwm.duty[2]);
}

static void test_gamma(void)
{
    TEST_ASSERT_EQUAL_UINT16(0, headlight_gamma_permille(0));
    TEST_ASSERT_EQUAL_UINT16(1000, headlight_gamma_permille(255));
    TEST_ASSERT_UINT16_WITHIN(5, 218, headlight_gamma_permille(128));
    for (int v = 1; v < 256; v++) {
        TEST_ASSERT_TRUE(headlight_gamma_permille((uint8_t)v) >= headlight_gamma_permille((uint8_t)(v - 1)));
    }
}

static void test_color_brightness_balance(void)
{
    TEST_ASSERT_EQUAL_INT32(0, headlight_set_color(&hl, HEADLIGHT_RED));
    TEST_ASSERT_EQUAL_UINT16(1000, pwm.duty[0]);
    TEST_ASSERT_EQUAL_UINT16(0, pwm.duty[1]);
    TEST_ASSERT_EQUAL_INT32(0, headlight_set_brightness(&hl, 50));
    TEST_ASSERT_EQUAL_UINT16(500, pwm.duty[0]);
    TEST_ASSERT_EQUAL_INT32(0, headlight_set_color(&hl, HEADLIGHT_WHITE));
    TEST_ASSERT_EQUAL_INT32(0, headlight_set_balance(&hl, 100, 60, 40));
    TEST_ASSERT_EQUAL_UINT16(500, pwm.duty[0]);
    TEST_ASSERT_EQUAL_UINT16(300, pwm.duty[1]);
    TEST_ASSERT_EQUAL_UINT16(200, pwm.duty[2]);
    TEST_ASSERT_EQUAL_INT32(-EINVAL, headlight_set_brightness(&hl, 101));
}

static void test_names(void)
{
    headlight_rgb_s c;
    TEST_ASSERT_EQUAL_INT32(0, headlight_color_by_name("amber", &c));
    TEST_ASSERT_EQUAL_UINT8(255, c.r);
    TEST_ASSERT_EQUAL_UINT8(110, c.g);
    TEST_ASSERT_EQUAL_INT32(-ENOENT, headlight_color_by_name("plaid", &c));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_starts_off);
    RUN_TEST(test_gamma);
    RUN_TEST(test_color_brightness_balance);
    RUN_TEST(test_names);
    return UNITY_END();
}
