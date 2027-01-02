/*
 * test_flashlog.c
 *
 * Host tests for flashlog.c (Unity) against a fake NOR flash: writes can
 * only clear bits, erase sets a sector to 0xFF.
 *
 * FLASHLOG_IMAGE=<path>: also write a small image there for checking
 * scripts/logs.py against the C encoder.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2027 haleighv
 * SPDX-License-Identifier: MIT
 */
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "unity.h"
#include "flashlog.h"

#define SECTORS 4
static uint8_t  mem[SECTORS * FLASHLOG_SECTOR];
static uint32_t erases[SECTORS];
static int      fail_write_after;      /* >0: writes after this many bytes are torn */
static bool     nor_violation;

static int32_t fk_read(void *ctx, uint32_t off, void *buf, size_t len)
{
    (void)ctx;
    memcpy(buf, mem + off, len);
    return 0;
}

static int32_t fk_write(void *ctx, uint32_t off, const void *buf, size_t len)
{
    (void)ctx;
    const uint8_t *p = buf;
    for (size_t i = 0; i < len; i++) {
        if (fail_write_after > 0 && (int)i >= fail_write_after) {
            fail_write_after = 0;
            return -EIO;        /* power lost: the rest never lands */
        }
        if ((p[i] & mem[off + i]) != p[i]) {
            nor_violation = true;   /* would need a 0 -> 1 */
        }
        mem[off + i] &= p[i];
    }
    return 0;
}

static int32_t fk_erase(void *ctx, uint32_t off)
{
    (void)ctx;
    memset(mem + off, 0xFF, FLASHLOG_SECTOR);
    erases[off / FLASHLOG_SECTOR]++;
    return 0;
}

static const flashlog_io_s io = { fk_read, fk_write, fk_erase, NULL, sizeof(mem) };
static flashlog_s fl;

void setUp(void)
{
    memset(mem, 0xFF, sizeof(mem));
    memset(erases, 0, sizeof(erases));
    fail_write_after = 0;
    nor_violation = false;
}

void tearDown(void)
{
    TEST_ASSERT_FALSE_MESSAGE(nor_violation, "wrote a 1 over a 0 without erasing");
}

typedef struct {
    int      n;
    uint32_t first_seq, last_seq;
    char     last[FLASHLOG_TEXT_MAX + 1];
    char     first[FLASHLOG_TEXT_MAX + 1];
    uint16_t last_boot;
    bool     in_order;
} seen_s;

static bool collect(const flashlog_rec_s *r, void *arg)
{
    seen_s *s = arg;
    if (s->n == 0) {
        s->first_seq = r->seq;
        strcpy(s->first, r->text);
        s->in_order = true;
    } else if (r->seq != s->last_seq + 1) {
        s->in_order = false;
    }
    s->n++;
    s->last_seq = r->seq;
    s->last_boot = r->boot;
    strcpy(s->last, r->text);
    return true;
}

static seen_s walk(void)
{
    seen_s s = { 0 };
    (void)flashlog_walk(&fl, collect, &s);
    return s;
}

static void add(const char *t)
{
    TEST_ASSERT_EQUAL(0, flashlog_append(&fl, 'I', 1234, 0, t, strlen(t)));
}

static void test_blank_is_formatted_and_boot_1(void)
{
    TEST_ASSERT_EQUAL(0, flashlog_init(&fl, &io));
    TEST_ASSERT_EQUAL(1, fl.boot);
    TEST_ASSERT_EQUAL(0, walk().n);
}

static void test_round_trip(void)
{
    TEST_ASSERT_EQUAL(0, flashlog_init(&fl, &io));
    TEST_ASSERT_EQUAL(0, flashlog_append(&fl, 'W', 4321, 1798865148123LL, "wifi: hello", 11));
    seen_s s = walk();
    TEST_ASSERT_EQUAL(1, s.n);
    TEST_ASSERT_EQUAL_STRING("wifi: hello", s.last);
}

static bool grab(const flashlog_rec_s *r, void *a)
{
    *(flashlog_rec_s *)a = *r;
    return false;
}

static void test_fields(void)
{
    TEST_ASSERT_EQUAL(0, flashlog_init(&fl, &io));
    TEST_ASSERT_EQUAL(0, flashlog_append(&fl, 'E', 4321, 1798865148123LL, "charge: hot", 11));
    flashlog_rec_s r;
    TEST_ASSERT_EQUAL(1, flashlog_walk(&fl, grab, &r));
    TEST_ASSERT_EQUAL_CHAR('E', r.level);
    TEST_ASSERT_EQUAL(1, r.seq);
    TEST_ASSERT_EQUAL(1, r.boot);
    TEST_ASSERT_EQUAL(4321, r.uptime_ms);
    TEST_ASSERT_TRUE(r.utc_ms == 1798865148123LL);
    TEST_ASSERT_EQUAL_STRING("charge: hot", r.text);
}

static void test_reopen_carries_on_and_counts_boots(void)
{
    TEST_ASSERT_EQUAL(0, flashlog_init(&fl, &io));
    add("one");
    add("two");
    TEST_ASSERT_EQUAL(0, flashlog_init(&fl, &io));      /* reboot */
    TEST_ASSERT_EQUAL(2, fl.boot);
    add("three");
    seen_s s = walk();
    TEST_ASSERT_EQUAL(3, s.n);
    TEST_ASSERT_TRUE(s.in_order);
    TEST_ASSERT_EQUAL(2, s.last_boot);
    TEST_ASSERT_EQUAL_STRING("three", s.last);
}

static void test_long_text_is_cut(void)
{
    char big[400];
    memset(big, 'x', sizeof(big));
    TEST_ASSERT_EQUAL(0, flashlog_init(&fl, &io));
    TEST_ASSERT_EQUAL(0, flashlog_append(&fl, 'I', 0, 0, big, sizeof(big)));
    TEST_ASSERT_EQUAL(FLASHLOG_TEXT_MAX, strlen(walk().last));
}

static void test_wraps_and_drops_the_oldest(void)
{
    TEST_ASSERT_EQUAL(0, flashlog_init(&fl, &io));
    char t[64];
    for (int i = 0; i < 1000; i++) {            /* ~64 B each: many times around 4 sectors */
        snprintf(t, sizeof(t), "line %04d ................................", i);
        add(t);
    }
    seen_s s = walk();
    TEST_ASSERT_TRUE(s.in_order);
    TEST_ASSERT_EQUAL_STRING("line 0999 ................................", s.last);
    TEST_ASSERT_EQUAL(1000, s.last_seq);
    TEST_ASSERT_TRUE(s.n > 150 && s.n < 256);   /* 3 to 4 sectors' worth kept */
    for (int i = 0; i < SECTORS; i++) {
        TEST_ASSERT_TRUE(erases[i] >= 3);       /* wear spread evenly */
    }
    /* and it picks up where it was after a reboot */
    TEST_ASSERT_EQUAL(0, flashlog_init(&fl, &io));
    add("after");
    s = walk();
    TEST_ASSERT_EQUAL(1001, s.last_seq);
    TEST_ASSERT_TRUE(s.in_order);
}

static void test_torn_write_is_skipped_and_not_written_over(void)
{
    TEST_ASSERT_EQUAL(0, flashlog_init(&fl, &io));
    add("good one");
    fail_write_after = 30;                      /* header and a bit of text */
    TEST_ASSERT_NOT_EQUAL(0, flashlog_append(&fl, 'I', 0, 0, "this one is torn partway", 24));
    /* after the reboot: the torn record is skipped, new ones still land */
    TEST_ASSERT_EQUAL(0, flashlog_init(&fl, &io));
    add("next boot");
    seen_s s = walk();
    TEST_ASSERT_EQUAL(2, s.n);
    TEST_ASSERT_EQUAL_STRING("good one", s.first);
    TEST_ASSERT_EQUAL_STRING("next boot", s.last);
}

static void test_garbage_sector_is_ignored(void)
{
    TEST_ASSERT_EQUAL(0, flashlog_init(&fl, &io));
    add("kept");
    memset(mem + 2 * FLASHLOG_SECTOR, 0x5A, FLASHLOG_SECTOR);  /* not a log sector */
    TEST_ASSERT_EQUAL(0, flashlog_init(&fl, &io));
    seen_s s = walk();
    TEST_ASSERT_EQUAL(1, s.n);
    add("still works");
    TEST_ASSERT_EQUAL(2, walk().n);
}

static void test_erase_and_stats(void)
{
    TEST_ASSERT_EQUAL(0, flashlog_init(&fl, &io));
    add("a");
    add("b");
    flashlog_stats_s st;
    TEST_ASSERT_EQUAL(0, flashlog_stats(&fl, &st));
    TEST_ASSERT_EQUAL(2, st.records);
    TEST_ASSERT_EQUAL(1, st.oldest_seq);
    TEST_ASSERT_EQUAL(2, st.newest_seq);
    TEST_ASSERT_EQUAL(FLASHLOG_SECTOR_HDR + 2 * 32, st.bytes_used);
    TEST_ASSERT_EQUAL(0, flashlog_erase(&fl));
    TEST_ASSERT_EQUAL(0, walk().n);
    add("c");
    TEST_ASSERT_EQUAL(1, walk().n);
}

static void test_kept_record_from_an_earlier_boot(void)
{
    TEST_ASSERT_EQUAL(0, flashlog_init(&fl, &io));
    TEST_ASSERT_EQUAL(0, flashlog_init(&fl, &io));      /* boot 2 */
    TEST_ASSERT_EQUAL(0, flashlog_append_boot(&fl, 1, 'E', 99, 0, "before the crash", 16));
    flashlog_rec_s r;
    (void)flashlog_walk(&fl, grab, &r);
    TEST_ASSERT_EQUAL(1, r.boot);
}

/* A small known image for checking scripts/logs.py */
static void test_write_image_for_decoder(void)
{
    const char *path = getenv("FLASHLOG_IMAGE");
    if (path == NULL) {
        TEST_IGNORE_MESSAGE("set FLASHLOG_IMAGE to write one");
    }
    TEST_ASSERT_EQUAL(0, flashlog_init(&fl, &io));
    TEST_ASSERT_EQUAL(0, flashlog_append(&fl, 'I', 327, 0, "main: munink test", 17));
    TEST_ASSERT_EQUAL(0, flashlog_append(&fl, 'W', 30467, 0, "charge: USB over voltage", 24));
    TEST_ASSERT_EQUAL(0, flashlog_init(&fl, &io));
    TEST_ASSERT_EQUAL(0, flashlog_append(&fl, 'I', 1000, 0, "main: second boot", 17));
    TEST_ASSERT_EQUAL(0, flashlog_append(&fl, 'I', 8477, 1798865148000LL, "clock: set", 10));
    FILE *fp = fopen(path, "wb");
    TEST_ASSERT_NOT_NULL(fp);
    fwrite(mem, 1, sizeof(mem), fp);
    fclose(fp);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_blank_is_formatted_and_boot_1);
    RUN_TEST(test_round_trip);
    RUN_TEST(test_fields);
    RUN_TEST(test_reopen_carries_on_and_counts_boots);
    RUN_TEST(test_long_text_is_cut);
    RUN_TEST(test_wraps_and_drops_the_oldest);
    RUN_TEST(test_torn_write_is_skipped_and_not_written_over);
    RUN_TEST(test_garbage_sector_is_ignored);
    RUN_TEST(test_erase_and_stats);
    RUN_TEST(test_kept_record_from_an_earlier_boot);
    RUN_TEST(test_write_image_for_decoder);
    return UNITY_END();
}
