/*
 * test_led_pattern.c
 *
 * Host tests for led_pattern.c (Unity): which layer wins, and the timing
 * of each pattern.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2027 haleighv
 * SPDX-License-Identifier: MIT
 */
#include "unity.h"
#include "led_pattern.h"

static led_pattern_s p;
static uint32_t next;

void setUp(void)
{
    led_pattern_init(&p);
}

void tearDown(void)
{
}

#define ASSERT_RGB(exp, got) do { \
        led_rgb_s e_ = (exp), g_ = (got); \
        TEST_ASSERT_EQUAL_UINT8(e_.r, g_.r); \
        TEST_ASSERT_EQUAL_UINT8(e_.g, g_.g); \
        TEST_ASSERT_EQUAL_UINT8(e_.b, g_.b); \
    } while (0)

static void test_off_by_default(void)
{
    ASSERT_RGB(LED_RGB_OFF, led_pattern_render(&p, 0, &next));
    TEST_ASSERT_EQUAL(0, next);
}

static void test_connected_solid_white(void)
{
    p.net = LED_NET_CONNECTED;
    ASSERT_RGB(LED_RGB_WHITE, led_pattern_render(&p, 1234, &next));
    TEST_ASSERT_EQUAL(0, next);
}

static void test_connecting_fades(void)
{
    p.net = LED_NET_CONNECTING;
    led_rgb_s dark = led_pattern_render(&p, 0, &next);
    TEST_ASSERT_EQUAL(LED_FRAME_MS, next);
    led_rgb_s peak = led_pattern_render(&p, LED_FADE_MS / 2, &next);
    led_rgb_s mid = led_pattern_render(&p, LED_FADE_MS / 4, &next);
    TEST_ASSERT_EQUAL_UINT8(0, dark.r);
    TEST_ASSERT_EQUAL_UINT8(255, peak.r);
    TEST_ASSERT_TRUE(mid.r > 100 && mid.r < 160);
    TEST_ASSERT_EQUAL_UINT8(mid.r, mid.b);      /* white */
}

static void test_setup_breathes_slower_and_never_dark(void)
{
    p.net = LED_NET_SETUP;
    led_rgb_s low = led_pattern_render(&p, 0, &next);
    led_rgb_s peak = led_pattern_render(&p, LED_BREATHE_MS / 2, &next);
    TEST_ASSERT_TRUE(low.r > 0 && low.r < 10);
    TEST_ASSERT_EQUAL_UINT8(255, peak.r);
    TEST_ASSERT_TRUE(LED_BREATHE_MS > LED_FADE_MS);
}

static void test_setup_beats_charging_beats_network(void)
{
    p.net = LED_NET_CONNECTED;
    p.power = LED_POWER_CHARGING;
    ASSERT_RGB(LED_RGB_AMBER, led_pattern_render(&p, 0, &next));
    p.power = LED_POWER_FULL;
    ASSERT_RGB(LED_RGB_GREEN, led_pattern_render(&p, 0, &next));
    p.net = LED_NET_SETUP;
    led_rgb_s c = led_pattern_render(&p, LED_BREATHE_MS / 2, &next);
    ASSERT_RGB(LED_RGB_WHITE, c);
}

static void test_single_blink_then_back(void)
{
    p.net = LED_NET_CONNECTED;
    TEST_ASSERT_TRUE(led_pattern_event(&p, LED_EVENT_FETCHED, 1000));
    ASSERT_RGB(LED_RGB_OFF, led_pattern_render(&p, 1000, &next));
    TEST_ASSERT_EQUAL(LED_BLINK_GAP_MS, next);
    ASSERT_RGB(LED_RGB_WHITE, led_pattern_render(&p, 1000 + LED_BLINK_GAP_MS, &next));
    ASSERT_RGB(LED_RGB_OFF, led_pattern_render(&p, 1000 + LED_BLINK_GAP_MS + LED_BLINK_ON_MS, &next));
    uint32_t end = 1000 + 2 * LED_BLINK_GAP_MS + LED_BLINK_ON_MS;
    ASSERT_RGB(LED_RGB_WHITE, led_pattern_render(&p, end, &next));    /* solid again */
    TEST_ASSERT_EQUAL(LED_EVENT_NONE, p.event);
}

static void test_error_blinks_red_for_5s(void)
{
    p.power = LED_POWER_CHARGING;
    (void)led_pattern_event(&p, LED_EVENT_ERROR, 0);
    int red = 0;
    for (uint32_t t = 0; t < LED_ERROR_MS; t += 50) {
        led_rgb_s c = led_pattern_render(&p, t, &next);
        TEST_ASSERT_EQUAL_UINT8(0, c.g);
        red += (c.r == 255);
    }
    TEST_ASSERT_EQUAL(LED_ERROR_MS / 50 / 2, red);
    ASSERT_RGB(LED_RGB_AMBER, led_pattern_render(&p, LED_ERROR_MS, &next));
}

static void test_low_battery_red_3s(void)
{
    (void)led_pattern_event(&p, LED_EVENT_LOW_BATTERY, 100);
    ASSERT_RGB(LED_RGB_RED, led_pattern_render(&p, 100, &next));
    TEST_ASSERT_EQUAL(LED_LOW_BATTERY_MS, next);
    ASSERT_RGB(LED_RGB_RED, led_pattern_render(&p, 100 + LED_LOW_BATTERY_MS - 1, &next));
    ASSERT_RGB(LED_RGB_OFF, led_pattern_render(&p, 100 + LED_LOW_BATTERY_MS, &next));
}

static void test_lower_event_doesnt_cut_in(void)
{
    (void)led_pattern_event(&p, LED_EVENT_ERROR, 0);
    TEST_ASSERT_FALSE(led_pattern_event(&p, LED_EVENT_FETCHED, 100));
    TEST_ASSERT_EQUAL(LED_EVENT_ERROR, p.event);
    TEST_ASSERT_TRUE(led_pattern_event(&p, LED_EVENT_LOW_BATTERY, 200));
    /* once the error is over, anything goes */
    led_pattern_init(&p);
    (void)led_pattern_event(&p, LED_EVENT_ERROR, 0);
    TEST_ASSERT_TRUE(led_pattern_event(&p, LED_EVENT_BUTTON, LED_ERROR_MS));
}

static void test_time_wraps(void)
{
    p.net = LED_NET_CONNECTED;
    (void)led_pattern_event(&p, LED_EVENT_BUTTON, 0xFFFFFFF0u);
    ASSERT_RGB(LED_RGB_WHITE, led_pattern_render(&p, 0xFFFFFFF0u + LED_BLINK_GAP_MS, &next));
}

static void test_names(void)
{
    led_event_t ev;
    TEST_ASSERT_TRUE(led_event_from_str("low-battery", &ev));
    TEST_ASSERT_EQUAL(LED_EVENT_LOW_BATTERY, ev);
    TEST_ASSERT_FALSE(led_event_from_str("none", &ev));
    TEST_ASSERT_EQUAL_STRING("fetched", led_event_name(LED_EVENT_FETCHED));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_off_by_default);
    RUN_TEST(test_connected_solid_white);
    RUN_TEST(test_connecting_fades);
    RUN_TEST(test_setup_breathes_slower_and_never_dark);
    RUN_TEST(test_setup_beats_charging_beats_network);
    RUN_TEST(test_single_blink_then_back);
    RUN_TEST(test_error_blinks_red_for_5s);
    RUN_TEST(test_low_battery_red_3s);
    RUN_TEST(test_lower_event_doesnt_cut_in);
    RUN_TEST(test_time_wraps);
    RUN_TEST(test_names);
    return UNITY_END();
}
