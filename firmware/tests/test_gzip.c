/*
 * test_gzip.c
 *
 * Host unit tests for gzip.c (Unity). Fixtures in tests/data:
 * - stop_sample.json          hand-made StopMonitoring response
 * - stop_sample.json.gz       gzip -n: no optional header fields
 * - stop_sample_fname.json.gz gzip:    FNAME set ("stop_sample.json")
 *
 * Tests marked TODO are ignored until gzip.c is filled in. Delete the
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
#include "gzip.h"

/* --- Fixtures --- */

static uint8_t *load(const char *name, size_t *len)
{
    char path[512];
    snprintf(path, sizeof(path), "%s/%s", TEST_DATA_DIR, name);

    FILE *f = fopen(path, "rb");
    TEST_ASSERT_NOT_NULL_MESSAGE(f, path);
    fseek(f, 0, SEEK_END);
    *len = (size_t)ftell(f);
    fseek(f, 0, SEEK_SET);

    uint8_t *buf = malloc(*len);
    TEST_ASSERT_NOT_NULL(buf);
    TEST_ASSERT_EQUAL(*len, fread(buf, 1, *len, f));
    fclose(f);
    return buf;
}

static uint8_t *json, *gz, *gz_fname;
static size_t   json_len, gz_len, gz_fname_len;

void setUp(void)
{
    json     = load("stop_sample.json", &json_len);
    gz       = load("stop_sample.json.gz", &gz_len);
    gz_fname = load("stop_sample_fname.json.gz", &gz_fname_len);
}

void tearDown(void)
{
    free(json);
    free(gz);
    free(gz_fname);
}

/* --- Detection --- */

static void test_detects_gzip(void)
{
    TEST_ASSERT_TRUE(gzip_is_gzip(gz, gz_len));
    TEST_ASSERT_FALSE(gzip_is_gzip(json, json_len));
}

static void test_too_short_is_not_gzip(void)
{
    TEST_ASSERT_FALSE(gzip_is_gzip(gz, 4));
}

static void test_not_gzip_is_rejected(void)
{
    uint8_t out[64];
    size_t  n;
    TEST_ASSERT_EQUAL(GZIP_ERR_NOT_GZIP, gzip_inflate(json, json_len, out, sizeof(out), &n));
}

/* --- Trailer --- */

static void test_uncompressed_size_from_trailer(void)
{
    TEST_IGNORE_MESSAGE("TODO: gzip_uncompressed_size()");
    TEST_ASSERT_EQUAL(json_len, gzip_uncompressed_size(gz, gz_len));
}

/* --- Inflate --- */

static void check_inflates_to_sample(const uint8_t *src, size_t len)
{
    uint8_t *out = malloc(json_len);
    size_t   n   = 0;

    TEST_ASSERT_EQUAL(GZIP_OK, gzip_inflate(src, len, out, json_len, &n));
    TEST_ASSERT_EQUAL(json_len, n);
    TEST_ASSERT_EQUAL_MEMORY(json, out, json_len);
    free(out);
}

static void test_inflates_plain_header(void)
{
    TEST_IGNORE_MESSAGE("TODO: header_len() and gzip_inflate()");
    check_inflates_to_sample(gz, gz_len);
}

static void test_inflates_with_fname(void)
{
    TEST_IGNORE_MESSAGE("TODO: skip FNAME in header_len()");
    check_inflates_to_sample(gz_fname, gz_fname_len);
}

static void test_dst_too_small(void)
{
    TEST_IGNORE_MESSAGE("TODO: ISIZE check in gzip_inflate()");
    uint8_t out[16];
    size_t  n;
    TEST_ASSERT_EQUAL(GZIP_ERR_TOO_BIG, gzip_inflate(gz, gz_len, out, sizeof(out), &n));
}

static void test_bad_method(void)
{
    uint8_t out[64];
    size_t  n;
    gz[2] = 7;      /* only 8 (deflate) is valid */
    TEST_ASSERT_EQUAL(GZIP_ERR_HEADER, gzip_inflate(gz, gz_len, out, sizeof(out), &n));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_detects_gzip);
    RUN_TEST(test_too_short_is_not_gzip);
    RUN_TEST(test_not_gzip_is_rejected);
    RUN_TEST(test_uncompressed_size_from_trailer);
    RUN_TEST(test_inflates_plain_header);
    RUN_TEST(test_inflates_with_fname);
    RUN_TEST(test_dst_too_small);
    RUN_TEST(test_bad_method);
    return UNITY_END();
}
