/*
 * test_transit.c
 *
 * Host unit tests for transit.c (Unity). Uses tests/data/stop_sample.json,
 * a hand-made response with the same shape and arrival times as a real
 * fetch of stop 16729 (3 arrivals of the 31, "now" 23:54:00Z).
 *
 * Tests marked TODO are ignored until transit.c is filled in. Delete the
 * TEST_IGNORE_MESSAGE() line as you implement each piece.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "unity.h"
#include "transit.h"

static char  *json;
static size_t json_len;

void setUp(void)
{
    char path[512];
    snprintf(path, sizeof(path), "%s/stop_sample.json", TEST_DATA_DIR);

    FILE *f = fopen(path, "rb");
    TEST_ASSERT_NOT_NULL_MESSAGE(f, path);
    fseek(f, 0, SEEK_END);
    json_len = (size_t)ftell(f);
    fseek(f, 0, SEEK_SET);

    json = malloc(json_len + 3);        /* room to prepend a BOM */
    TEST_ASSERT_NOT_NULL(json);
    TEST_ASSERT_EQUAL(json_len, fread(json, 1, json_len, f));
    fclose(f);
}

void tearDown(void)
{
    free(json);
}

/* --- Time --- */

static void test_parse_time_epoch(void)
{
    int64_t t;
    TEST_ASSERT_TRUE(transit_parse_time("1970-01-01T00:00:00Z", &t));
    TEST_ASSERT_EQUAL_INT64(0, t);
}

static void test_parse_time_real(void)
{
    int64_t t;
    TEST_ASSERT_TRUE(transit_parse_time("2026-12-01T00:03:12Z", &t));
    TEST_ASSERT_EQUAL_INT64(1796083392, t);     /* date -u -d 2026-12-01T00:03:12Z +%s */
}

static void test_parse_time_rejects_junk(void)
{
    int64_t t;
    TEST_ASSERT_FALSE(transit_parse_time("not a time", &t));
    TEST_ASSERT_FALSE(transit_parse_time("2026-12-01", &t));
}

/* --- Parse --- */

static void test_rejects_non_json(void)
{
    transit_arrivals_s a;
    TEST_ASSERT_EQUAL(TRANSIT_ERR_JSON, transit_parse("<html>", 6, &a));
}

static void test_rejects_wrong_shape(void)
{
    transit_arrivals_s a;
    const char *s = "{\"hello\":1}";
    TEST_ASSERT_EQUAL(TRANSIT_ERR_SHAPE, transit_parse(s, strlen(s), &a));
}

static void test_parses_sample(void)
{
    transit_arrivals_s a;
    TEST_ASSERT_EQUAL(TRANSIT_OK, transit_parse(json, json_len, &a));
    TEST_ASSERT_EQUAL_UINT8(3, a.count);
    TEST_ASSERT_EQUAL_STRING("31", a.arrivals[0].line);
    TEST_ASSERT_EQUAL_STRING("Cyril Magnin St & Market St", a.arrivals[0].dest);
}

static void test_minutes_until(void)
{
    transit_arrivals_s a;
    TEST_ASSERT_EQUAL(TRANSIT_OK, transit_parse(json, json_len, &a));
    /* now 23:54:00 -> 00:03:12, 00:21:38, 00:41:38 */
    TEST_ASSERT_EQUAL_INT(9,  transit_minutes_until(&a, 0));
    TEST_ASSERT_EQUAL_INT(27, transit_minutes_until(&a, 1));
    TEST_ASSERT_EQUAL_INT(47, transit_minutes_until(&a, 2));
}

static void test_skips_bom(void)
{
    memmove(json + 3, json, json_len);
    json[0] = (char)0xEF;
    json[1] = (char)0xBB;
    json[2] = (char)0xBF;

    transit_arrivals_s a;
    TEST_ASSERT_EQUAL(TRANSIT_OK, transit_parse(json, json_len + 3, &a));
    TEST_ASSERT_EQUAL_UINT8(3, a.count);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_parse_time_epoch);
    RUN_TEST(test_parse_time_real);
    RUN_TEST(test_parse_time_rejects_junk);
    RUN_TEST(test_rejects_non_json);
    RUN_TEST(test_rejects_wrong_shape);
    RUN_TEST(test_parses_sample);
    RUN_TEST(test_minutes_until);
    RUN_TEST(test_skips_bom);
    return UNITY_END();
}
