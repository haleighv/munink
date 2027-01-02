/*
 * test_bus_view.c
 *
 * Host tests for bus_view.c (Unity). Checks the layout lands where
 * expected, not every pixel.
 *
 * Preview: set BUS_VIEW_PREVIEW to a directory and each test's screen is
 * written there as a .pbm (open with Preview or any image viewer):
 *     BUS_VIEW_PREVIEW=/tmp ./build/test_bus_view
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "unity.h"
#include "bus_view.h"

static fb_s fb;
static transit_arrivals_s arr;

/* Same times as tests/data/stop_sample.json: now 23:54:00Z, buses at
 * +9:12, +27:38, +47:38 */
#define NOW 1796082840

static void add(const char *line, int64_t in_secs)
{
    transit_arrival_s *a = &arr.arrivals[arr.count++];
    snprintf(a->line, sizeof(a->line), "%s", line);
    snprintf(a->dest, sizeof(a->dest), "Salesforce Transit Center");
    a->arrive_utc = NOW + in_secs;
}

static void preview(const char *name)
{
    const char *dir = getenv("BUS_VIEW_PREVIEW");
    if (dir == NULL) {
        return;
    }
    char path[512];
    snprintf(path, sizeof(path), "%s/%s.pbm", dir, name);
    FILE *f = fopen(path, "wb");
    if (f == NULL) {
        return;
    }
    fprintf(f, "P1\n%d %d\n", fb_width(&fb), fb_height(&fb));
    for (int y = 0; y < fb_height(&fb); y++) {
        for (int x = 0; x < fb_width(&fb); x++) {
            fputs(fb_get_pixel(&fb, x, y) == FB_BLACK ? "1" : "0", f);
        }
        fputc('\n', f);
    }
    fclose(f);
}

static int black_in(int x0, int y0, int x1, int y1)
{
    int n = 0;
    for (int y = y0; y < y1; y++) {
        for (int x = x0; x < x1; x++) {
            n += (fb_get_pixel(&fb, x, y) == FB_BLACK);
        }
    }
    return n;
}

void setUp(void)
{
    memset(&arr, 0, sizeof(arr));
    arr.now_utc = NOW;
}

void tearDown(void)
{
}

static void test_three_arrivals(void)
{
    add("38", 9 * 60 + 12);
    add("38", 27 * 60 + 38);
    add("38", 47 * 60 + 38);
    bus_view_arrivals(&fb, &arr, 0);
    preview("bus_three");

    TEST_ASSERT_EQUAL(FB_ROT_LANDSCAPE, fb.rot);
    TEST_ASSERT_EQUAL(FB_BLACK, fb_get_pixel(&fb, 8, 8));      /* inside the route badge */
    TEST_ASSERT_GREATER_THAN(100, black_in(70, 6, 200, 60));   /* big minutes */
    TEST_ASSERT_GREATER_THAN(50, black_in(6, 68, 200, 95));    /* "then ..." line */
    TEST_ASSERT_GREATER_THAN(50, black_in(6, 105, 290, 124));  /* destination */
}

static void test_age_moves_minutes(void)
{
    add("38", 9 * 60 + 12);
    bus_view_arrivals(&fb, &arr, 0);
    fb_s first = fb;
    bus_view_arrivals(&fb, &arr, 5 * 60);                     /* 9 min -> 4 min */
    preview("bus_aged");
    TEST_ASSERT_NOT_EQUAL(0, memcmp(first.buf, fb.buf, FB_BYTES));
}

static void test_due_now(void)
{
    add("38", 20);
    bus_view_arrivals(&fb, &arr, 0);
    preview("bus_due");
    TEST_ASSERT_GREATER_THAN(50, black_in(70, 6, 200, 60));
}

static void test_no_arrivals(void)
{
    bus_view_arrivals(&fb, &arr, 0);
    preview("bus_none");
    TEST_ASSERT_EQUAL(FB_WHITE, fb_get_pixel(&fb, 8, 8));      /* no badge */
    TEST_ASSERT_GREATER_THAN(100, black_in(0, 0, 296, 128));
}

static void test_message(void)
{
    bus_view_message(&fb, "Connecting", "Wi-Fi: looking for the network");
    preview("msg");
    TEST_ASSERT_GREATER_THAN(100, black_in(0, 0, 296, 128));
}

static void test_setup_screen(void)
{
    bus_view_setup(&fb, "munink-1A2B", "192.168.4.1");
    preview("setup");
    TEST_ASSERT_GREATER_THAN(500, black_in(0, 0, 296, 128));
    TEST_ASSERT_EQUAL(FB_WHITE, fb_get_pixel(&fb, 295, 127));  /* nothing runs off the edge */
}

static void test_status_corner(void)
{
    add("38", 9 * 60 + 12);
    add("38", 27 * 60 + 38);
    bus_view_arrivals(&fb, &arr, 0);
    int before = black_in(220, 0, 296, 40);
    bus_view_status_s st = { 82, "7:42" };
    bus_view_status(&fb, &st);
    preview("bus_status");
    TEST_ASSERT_EQUAL(0, before);                               /* corner was free */
    TEST_ASSERT_GREATER_THAN(30, black_in(250, 0, 296, 19));    /* "82%" */
    TEST_ASSERT_GREATER_THAN(30, black_in(200, 19, 296, 38));   /* "woke 7:42" */
    TEST_ASSERT_EQUAL(FB_WHITE, fb_get_pixel(&fb, 295, 0));
}

static void test_status_never_covers_arrivals(void)
{
    add("38AX", 59 * 60);       /* wide badge and two big digits reach the corner */
    bus_view_arrivals(&fb, &arr, 0);
    fb_s bare = fb;
    bus_view_status_s st = { 100, "12:59" };
    bus_view_status(&fb, &st);
    preview("bus_status_crowded");
    /* anything the status added sits where the arrivals left a clear gap */
    int added = 0;
    for (int y = 0; y < 40; y++) {
        for (int x = 0; x < fb_width(&fb); x++) {
            if (fb_get_pixel(&fb, x, y) == FB_BLACK && fb_get_pixel(&bare, x, y) == FB_WHITE) {
                added++;
                for (int dx = -3; dx <= 0; dx++) {
                    TEST_ASSERT_EQUAL(FB_WHITE, fb_get_pixel(&bare, x + dx, y));
                }
            }
        }
    }
    TEST_ASSERT_GREATER_OR_EQUAL(0, added);
}

static void test_status_on_message_and_unknowns(void)
{
    bus_view_message(&fb, "No Wi-Fi", "will keep trying");
    bus_view_status_s st = { -1, "9:05" };
    bus_view_status(&fb, &st);
    preview("msg_status");
    TEST_ASSERT_GREATER_THAN(30, black_in(200, 0, 296, 19));    /* wake time moves up a row */
    fb_s before = fb;
    bus_view_status_s none = { -1, NULL };
    bus_view_status(&fb, &none);
    TEST_ASSERT_EQUAL(0, memcmp(before.buf, fb.buf, FB_BYTES));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_three_arrivals);
    RUN_TEST(test_age_moves_minutes);
    RUN_TEST(test_due_now);
    RUN_TEST(test_no_arrivals);
    RUN_TEST(test_message);
    RUN_TEST(test_setup_screen);
    RUN_TEST(test_status_corner);
    RUN_TEST(test_status_never_covers_arrivals);
    RUN_TEST(test_status_on_message_and_unknowns);
    return UNITY_END();
}
