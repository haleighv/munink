/*
 * test_button.c
 *
 * Host tests for button.c (Unity): the charger's WAKE1/WAKE2/interrupt
 * timing turned into gestures.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2027 haleighv
 * SPDX-License-Identifier: MIT
 */
#include "unity.h"
#include "button.h"

/* As set in the charger: 300 ms, 2 s, 5 s; 4 s boot window */
#define W1      300
#define W2      2000
#define LONG    5000
#define BOOTWIN 4000
#define T0      10000       /* a press well after boot */

static button_s b;
static button_gesture_t out[BUTTON_MAX_OUT];
static uint8_t n;

void setUp(void)
{
    button_init(&b, W1, W2, LONG, 0, BOOTWIN);
    n = 0;
}

void tearDown(void)
{
}

/* The charger's view of a press starting at t that lasts held_ms:
 * WAKE1 at +300, WAKE2 at +2000, interrupt at +5000 (if held that long).
 * Returns the gestures in order, ticking every 50 ms up to t + 8 s. */
static uint8_t run_press(uint32_t t, uint32_t held_ms, button_gesture_t *all)
{
    uint8_t total = 0;
    for (uint32_t now = t; now <= t + 8000; now += 50) {
        uint32_t dt = now - t;
        bool w1 = (dt == W1) && held_ms >= W1;
        bool w2 = (dt == W2) && held_ms >= W2;
        bool irq = (dt == LONG) && held_ms >= LONG;
        if (w1 || w2 || irq) {
            n = button_feed(&b, w1, w2, true, now, out);
        } else {
            out[0] = button_tick(&b, now);
            n = (out[0] != BUTTON_NONE);
        }
        for (uint8_t i = 0; i < n; i++) {
            all[total++] = out[i];
        }
    }
    return total;
}

static void test_short_tap_not_seen(void)
{
    button_gesture_t all[8];
    TEST_ASSERT_EQUAL(0, run_press(T0, 200, all));
}

static void test_click(void)
{
    button_gesture_t all[8];
    TEST_ASSERT_EQUAL(2, run_press(T0, 600, all));
    TEST_ASSERT_EQUAL(BUTTON_DOWN, all[0]);
    TEST_ASSERT_EQUAL(BUTTON_CLICK, all[1]);
}

static void test_click_reported_after_wake2_is_overdue(void)
{
    n = button_feed(&b, true, false, true, T0 + W1, out);
    TEST_ASSERT_EQUAL(1, n);
    TEST_ASSERT_EQUAL(BUTTON_DOWN, out[0]);
    uint32_t wait = button_wait_ms(&b, T0 + W1);
    TEST_ASSERT_EQUAL(W2 - W1 + BUTTON_CLICK_MARGIN_MS, wait);
    TEST_ASSERT_EQUAL(BUTTON_NONE, button_tick(&b, T0 + W1 + wait - 1));
    TEST_ASSERT_EQUAL(BUTTON_CLICK, button_tick(&b, T0 + W1 + wait));
    TEST_ASSERT_EQUAL(UINT32_MAX, button_wait_ms(&b, T0 + W1 + wait));
}

static void test_press(void)
{
    button_gesture_t all[8];
    TEST_ASSERT_EQUAL(2, run_press(T0, 3000, all));
    TEST_ASSERT_EQUAL(BUTTON_DOWN, all[0]);
    TEST_ASSERT_EQUAL(BUTTON_PRESS, all[1]);
}

static void test_long_press_reports_press_then_long(void)
{
    button_gesture_t all[8];
    TEST_ASSERT_EQUAL(3, run_press(T0, 6000, all));
    TEST_ASSERT_EQUAL(BUTTON_DOWN, all[0]);
    TEST_ASSERT_EQUAL(BUTTON_PRESS, all[1]);
    TEST_ASSERT_EQUAL(BUTTON_LONG_PRESS, all[2]);
}

static void test_charging_interrupt_is_not_a_long_press(void)
{
    (void)button_feed(&b, true, false, true, T0 + W1, out);
    (void)button_feed(&b, false, true, true, T0 + W2, out);
    /* USB plugged in 1 s after WAKE2: too early for the long press */
    n = button_feed(&b, false, false, true, T0 + W2 + 1000, out);
    TEST_ASSERT_EQUAL(0, n);
    /* nor with no press going on */
    button_init(&b, W1, W2, LONG, 0, BOOTWIN);
    TEST_ASSERT_EQUAL(0, button_feed(&b, false, false, true, T0, out));
}

static void test_held_gives_up_after_the_long_window(void)
{
    (void)button_feed(&b, true, false, true, T0 + W1, out);
    (void)button_feed(&b, false, true, true, T0 + W2, out);
    uint32_t late = T0 + LONG + BUTTON_LONG_LATE_MS + 1;
    TEST_ASSERT_EQUAL(BUTTON_NONE, button_tick(&b, late));
    TEST_ASSERT_EQUAL(0, button_feed(&b, false, false, true, late + 10, out));
}

static void test_hold_on_boot(void)
{
    button_gesture_t all[8];
    TEST_ASSERT_EQUAL(2, run_press(500, 6000, all));
    TEST_ASSERT_EQUAL(BUTTON_DOWN, all[0]);
    TEST_ASSERT_EQUAL(BUTTON_HOLD_ON_BOOT, all[1]);     /* no press, no long press */
}

static void test_press_that_turned_it_on_is_not_a_click(void)
{
    button_gesture_t all[8];
    TEST_ASSERT_EQUAL(1, run_press(0, 600, all));
    TEST_ASSERT_EQUAL(BUTTON_DOWN, all[0]);
}

static void test_flags_read_late_together(void)
{
    /* Both flags already latched at the first read after boot */
    n = button_feed(&b, true, true, false, 1500, out);
    TEST_ASSERT_EQUAL(2, n);
    TEST_ASSERT_EQUAL(BUTTON_DOWN, out[0]);
    TEST_ASSERT_EQUAL(BUTTON_HOLD_ON_BOOT, out[1]);
    /* Later, not from boot: WAKE2 without its WAKE1 */
    button_init(&b, W1, W2, LONG, 0, BOOTWIN);
    n = button_feed(&b, false, true, false, T0, out);
    TEST_ASSERT_EQUAL(2, n);
    TEST_ASSERT_EQUAL(BUTTON_DOWN, out[0]);
    TEST_ASSERT_EQUAL(BUTTON_PRESS, out[1]);
}

/* From the rev A log: each click brought a second WAKE1 ~1.8-2 s later,
 * and a long press one ~0.3 s later. Each press is still one gesture. */
static void test_repeat_wake1_on_a_click_is_the_same_press(void)
{
    (void)button_feed(&b, true, false, true, T0 + W1, out);
    TEST_ASSERT_EQUAL(0, button_feed(&b, true, false, true, T0 + W1 + 1820, out));
    TEST_ASSERT_EQUAL(BUTTON_CLICK, button_tick(&b, T0 + W1 + W2 - W1 + BUTTON_CLICK_MARGIN_MS));
    /* and one just after the click was decided */
    TEST_ASSERT_EQUAL(0, button_feed(&b, true, false, true, T0 + W2 + BUTTON_CLICK_MARGIN_MS + 200, out));
    TEST_ASSERT_EQUAL(BUTTON_NONE, button_tick(&b, T0 + 10000));
}

static void test_repeat_wake1_after_a_long_press_is_ignored(void)
{
    (void)button_feed(&b, true, false, true, T0 + W1, out);
    (void)button_feed(&b, false, true, true, T0 + W2, out);
    n = button_feed(&b, true, false, true, T0 + W2 + 1500, out);    /* while held */
    TEST_ASSERT_EQUAL(0, n);
    n = button_feed(&b, false, false, true, T0 + LONG, out);
    TEST_ASSERT_EQUAL(1, n);
    TEST_ASSERT_EQUAL(BUTTON_LONG_PRESS, out[0]);
    TEST_ASSERT_EQUAL(0, button_feed(&b, true, false, true, T0 + LONG + 290, out));
    TEST_ASSERT_EQUAL(BUTTON_NONE, button_tick(&b, T0 + LONG + 5000));
}

static void test_next_press_after_the_quiet_time_counts(void)
{
    button_gesture_t all[8];
    TEST_ASSERT_EQUAL(2, run_press(T0, 600, all));
    uint32_t t = T0 + W2 + BUTTON_CLICK_MARGIN_MS + BUTTON_QUIET_MS;
    n = button_feed(&b, true, false, true, t, out);
    TEST_ASSERT_EQUAL(1, n);
    TEST_ASSERT_EQUAL(BUTTON_DOWN, out[0]);
}

/* --- GPIO button --- */

static button_pin_s pb;

/* Level is pressed from t_down to t_up (ms after 10000); run 1 ms steps,
 * collecting gestures, like the task would */
static uint8_t run_pin(uint32_t t_down, uint32_t t_up, bool bounce, button_gesture_t *all)
{
    uint8_t total = 0;
    for (uint32_t t = 0; t < 9000; t++) {
        bool level = (t >= t_down && t < t_up);
        if (bounce && (t == t_down + 2 || t == t_up + 2)) {
            level = !level;                     /* contact bounce */
        }
        n = button_pin_update(&pb, level, 10000 + t, out);
        for (uint8_t i = 0; i < n; i++) {
            all[total++] = out[i];
        }
    }
    return total;
}

static void test_pin_click_at_release(void)
{
    button_gesture_t all[8];
    button_pin_init(&pb, 2000, 5000, 30, false, 10000);
    TEST_ASSERT_EQUAL(2, run_pin(100, 250, true, all));
    TEST_ASSERT_EQUAL(BUTTON_DOWN, all[0]);
    TEST_ASSERT_EQUAL(BUTTON_CLICK, all[1]);
}

static void test_pin_quick_tap_counts(void)
{
    button_gesture_t all[8];
    button_pin_init(&pb, 2000, 5000, 30, false, 10000);
    TEST_ASSERT_EQUAL(2, run_pin(100, 160, false, all));    /* 60 ms */
    TEST_ASSERT_EQUAL(BUTTON_CLICK, all[1]);
}

static void test_pin_bounce_only_is_nothing(void)
{
    button_gesture_t all[8];
    button_pin_init(&pb, 2000, 5000, 30, false, 10000);
    TEST_ASSERT_EQUAL(0, run_pin(100, 110, false, all));    /* 10 ms glitch */
}

static void test_pin_press_and_long(void)
{
    button_gesture_t all[8];
    button_pin_init(&pb, 2000, 5000, 30, false, 10000);
    TEST_ASSERT_EQUAL(2, run_pin(100, 3000, false, all));
    TEST_ASSERT_EQUAL(BUTTON_PRESS, all[1]);
    button_pin_init(&pb, 2000, 5000, 30, false, 10000);
    TEST_ASSERT_EQUAL(3, run_pin(100, 6000, false, all));
    TEST_ASSERT_EQUAL(BUTTON_LONG_PRESS, all[2]);
}

static void test_pin_press_reported_on_time(void)
{
    button_pin_init(&pb, 2000, 5000, 30, false, 0);
    (void)button_pin_update(&pb, true, 1000, out);
    TEST_ASSERT_EQUAL(30, button_pin_wait_ms(&pb, 1000));
    n = button_pin_update(&pb, true, 1030, out);
    TEST_ASSERT_EQUAL(BUTTON_DOWN, out[0]);
    TEST_ASSERT_EQUAL(2000 - 30, button_pin_wait_ms(&pb, 1030));
    n = button_pin_update(&pb, true, 3000, out);
    TEST_ASSERT_EQUAL(1, n);
    TEST_ASSERT_EQUAL(BUTTON_PRESS, out[0]);
    TEST_ASSERT_EQUAL(3000, button_pin_wait_ms(&pb, 3000));
}

static void test_pin_hold_on_boot(void)
{
    button_gesture_t all[8];
    button_pin_init(&pb, 2000, 5000, 30, true, 10000);      /* down at boot */
    TEST_ASSERT_EQUAL(1, run_pin(0, 6000, false, all));
    TEST_ASSERT_EQUAL(BUTTON_HOLD_ON_BOOT, all[0]);
    /* let go early: the press that woke it, nothing */
    button_pin_init(&pb, 2000, 5000, 30, true, 10000);
    TEST_ASSERT_EQUAL(0, run_pin(0, 500, false, all));
}

static void test_names(void)
{
    button_gesture_t g;
    TEST_ASSERT_TRUE(button_gesture_from_str("long-press", &g));
    TEST_ASSERT_EQUAL(BUTTON_LONG_PRESS, g);
    TEST_ASSERT_EQUAL_STRING("hold-on-boot", button_gesture_name(BUTTON_HOLD_ON_BOOT));
    TEST_ASSERT_FALSE(button_gesture_from_str("none", &g));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_short_tap_not_seen);
    RUN_TEST(test_click);
    RUN_TEST(test_click_reported_after_wake2_is_overdue);
    RUN_TEST(test_press);
    RUN_TEST(test_long_press_reports_press_then_long);
    RUN_TEST(test_charging_interrupt_is_not_a_long_press);
    RUN_TEST(test_held_gives_up_after_the_long_window);
    RUN_TEST(test_hold_on_boot);
    RUN_TEST(test_press_that_turned_it_on_is_not_a_click);
    RUN_TEST(test_flags_read_late_together);
    RUN_TEST(test_repeat_wake1_on_a_click_is_the_same_press);
    RUN_TEST(test_repeat_wake1_after_a_long_press_is_ignored);
    RUN_TEST(test_next_press_after_the_quiet_time_counts);
    RUN_TEST(test_pin_click_at_release);
    RUN_TEST(test_pin_quick_tap_counts);
    RUN_TEST(test_pin_bounce_only_is_nothing);
    RUN_TEST(test_pin_press_and_long);
    RUN_TEST(test_pin_press_reported_on_time);
    RUN_TEST(test_pin_hold_on_boot);
    RUN_TEST(test_names);
    return UNITY_END();
}
