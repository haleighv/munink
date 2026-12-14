/*
 * test_shake.c
 *
 * Shake gesture detector.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#include "unity.h"
#include "shake.h"

static shake_s s;
static uint32_t t;

void setUp(void)
{
    shake_init(&s, 700, 4, 1500);
    t = 0;
}

void tearDown(void) {}

/* Resting flat: z = 1 g */
static bool rest(uint32_t ms)
{
    bool hit = false;
    for (uint32_t i = 0; i < ms; i += 10, t += 10) {
        hit |= shake_feed(&s, 0, 0, 1000, t);
    }
    return hit;
}

/* One swing: a burst well away from 1 g, then back to rest */
static bool swing(int16_t x_mg)
{
    bool hit = false;
    for (int i = 0; i < 5; i++, t += 10) {
        hit |= shake_feed(&s, x_mg, 0, 1000, t);
    }
    hit |= rest(100);
    return hit;
}

static void test_rest_is_not_a_shake(void)
{
    TEST_ASSERT_FALSE(rest(10000));
}

static void test_shake_detected(void)
{
    rest(500);
    TEST_ASSERT_FALSE(swing(1800));
    TEST_ASSERT_FALSE(swing(-1800));
    TEST_ASSERT_FALSE(swing(1800));
    TEST_ASSERT_TRUE(swing(-1800));
}

static void test_pick_up_and_set_down_is_not_a_shake(void)
{
    rest(500);
    TEST_ASSERT_FALSE(swing(1500));     /* lift */
    TEST_ASSERT_FALSE(rest(800));
    TEST_ASSERT_FALSE(swing(1500));     /* set down */
    TEST_ASSERT_FALSE(rest(2000));
}

static void test_swings_too_slow(void)
{
    for (int i = 0; i < 6; i++) {
        TEST_ASSERT_FALSE(swing(i % 2 ? 1800 : -1800));
        rest(900);                      /* 1 s apart: never 4 in 1.5 s */
    }
}

static void test_small_motion_ignored(void)
{
    for (int i = 0; i < 20; i++) {
        TEST_ASSERT_FALSE(swing(i % 2 ? 500 : -500));
    }
}

static void test_held_tilt_counts_once(void)
{
    /* Held at a hard angle-plus-jolt: one long swing, not several */
    bool hit = false;
    for (int i = 0; i < 100; i++, t += 10) {
        hit |= shake_feed(&s, 1800, 0, 1000, t);
    }
    TEST_ASSERT_FALSE(hit);
}

static void test_resets_after_a_shake(void)
{
    rest(500);
    swing(1800); swing(-1800); swing(1800);
    TEST_ASSERT_TRUE(swing(-1800));
    TEST_ASSERT_FALSE(swing(1800));     /* counting starts over */
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_rest_is_not_a_shake);
    RUN_TEST(test_shake_detected);
    RUN_TEST(test_pick_up_and_set_down_is_not_a_shake);
    RUN_TEST(test_swings_too_slow);
    RUN_TEST(test_small_motion_ignored);
    RUN_TEST(test_held_tilt_counts_once);
    RUN_TEST(test_resets_after_a_shake);
    return UNITY_END();
}
