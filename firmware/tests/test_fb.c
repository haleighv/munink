/*
 * test_fb.c
 *
 * Host unit tests for fb.c (Unity). Mostly about the byte layout, since
 * that's what the panel sees: get it wrong and the image comes out
 * mirrored, shifted, or inverted.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#include "unity.h"
#include "fb.h"

static fb_s fb;

void setUp(void)
{
    fb_clear(&fb, FB_WHITE);
}

void tearDown(void)
{
}

static void test_clear_white_is_all_ones(void)
{
    for (int i = 0; i < FB_BYTES; i++) {
        TEST_ASSERT_EQUAL_HEX8(0xFF, fb.buf[i]);
    }
}

static void test_clear_black_is_all_zeros(void)
{
    fb_clear(&fb, FB_BLACK);
    for (int i = 0; i < FB_BYTES; i++) {
        TEST_ASSERT_EQUAL_HEX8(0x00, fb.buf[i]);
    }
}

static void test_top_left_pixel_is_msb_of_byte_0(void)
{
    fb_set_pixel(&fb, 0, 0, FB_BLACK);
    TEST_ASSERT_EQUAL_HEX8(0x7F, fb.buf[0]);
}

static void test_pixel_7_is_lsb_and_8_starts_next_byte(void)
{
    fb_set_pixel(&fb, 7, 0, FB_BLACK);
    fb_set_pixel(&fb, 8, 0, FB_BLACK);
    TEST_ASSERT_EQUAL_HEX8(0xFE, fb.buf[0]);
    TEST_ASSERT_EQUAL_HEX8(0x7F, fb.buf[1]);
}

static void test_row_stride(void)
{
    fb_set_pixel(&fb, 0, 1, FB_BLACK);
    TEST_ASSERT_EQUAL_HEX8(0xFF, fb.buf[0]);
    TEST_ASSERT_EQUAL_HEX8(0x7F, fb.buf[FB_STRIDE]);
}

static void test_bottom_right_pixel_is_last_bit(void)
{
    fb_set_pixel(&fb, FB_WIDTH - 1, FB_HEIGHT - 1, FB_BLACK);
    TEST_ASSERT_EQUAL_HEX8(0xFE, fb.buf[FB_BYTES - 1]);
}

static void test_off_screen_is_ignored(void)
{
    fb_set_pixel(&fb, -1, 0, FB_BLACK);
    fb_set_pixel(&fb, FB_WIDTH, 0, FB_BLACK);
    fb_set_pixel(&fb, 0, FB_HEIGHT, FB_BLACK);
    test_clear_white_is_all_ones();
}

static void test_get_matches_set(void)
{
    fb_set_pixel(&fb, 37, 101, FB_BLACK);
    TEST_ASSERT_EQUAL(FB_BLACK, fb_get_pixel(&fb, 37, 101));
    TEST_ASSERT_EQUAL(FB_WHITE, fb_get_pixel(&fb, 38, 101));
}

static void test_rect_clips_at_edges(void)
{
    fb_fill_rect(&fb, -5, -5, 10, 10, FB_BLACK);        /* only 0..4 x 0..4 on screen */
    TEST_ASSERT_EQUAL(FB_BLACK, fb_get_pixel(&fb, 0, 0));
    TEST_ASSERT_EQUAL(FB_BLACK, fb_get_pixel(&fb, 4, 4));
    TEST_ASSERT_EQUAL(FB_WHITE, fb_get_pixel(&fb, 5, 5));
    TEST_ASSERT_EQUAL(FB_WHITE, fb_get_pixel(&fb, 5, 0));
}

static void test_rect_byte_aligned(void)
{
    fb_fill_rect(&fb, 8, 0, 16, 1, FB_BLACK);           /* exactly bytes 1 and 2 */
    TEST_ASSERT_EQUAL_HEX8(0xFF, fb.buf[0]);
    TEST_ASSERT_EQUAL_HEX8(0x00, fb.buf[1]);
    TEST_ASSERT_EQUAL_HEX8(0x00, fb.buf[2]);
    TEST_ASSERT_EQUAL_HEX8(0xFF, fb.buf[3]);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_clear_white_is_all_ones);
    RUN_TEST(test_clear_black_is_all_zeros);
    RUN_TEST(test_top_left_pixel_is_msb_of_byte_0);
    RUN_TEST(test_pixel_7_is_lsb_and_8_starts_next_byte);
    RUN_TEST(test_row_stride);
    RUN_TEST(test_bottom_right_pixel_is_last_bit);
    RUN_TEST(test_off_screen_is_ignored);
    RUN_TEST(test_get_matches_set);
    RUN_TEST(test_rect_clips_at_edges);
    RUN_TEST(test_rect_byte_aligned);
    return UNITY_END();
}
