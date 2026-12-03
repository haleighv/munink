/*
 * test_ssd1680.c
 *
 * SSD1680 driver against a recorder: the fake SPI logs every byte with
 * the DC level it was sent at, so tests can check the command stream.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#include "unity.h"
#include "ssd1680.h"
#include "fake_time.h"

#include <string.h>

#define LOG_MAX     (3 * SSD1680_FRAME_BYTES)

/* --- Fakes --- */

typedef struct {
    hal_gpio_s gpio;
    bool       level;
} fake_pin_s;

static fake_pin_s dc, rst, busy;
static int        rst_pulses;           /* high -> low transitions */
static int        busy_reads_left;      /* BUSY reads high this many times */
static bool       busy_stuck;

static struct {
    hal_spi_s spi;
    uint8_t   byte[LOG_MAX];
    bool      is_data[LOG_MAX];
    size_t    n;
} rec;

static ssd1680_s dev;
static uint8_t   frame[SSD1680_FRAME_BYTES];
static uint8_t   prev[SSD1680_FRAME_BYTES];

static int32_t pin_set(hal_gpio_s *g, bool high)
{
    fake_pin_s *p = (fake_pin_s *)g;
    if (p == &rst && p->level && !high) {
        rst_pulses++;
    }
    p->level = high;
    return 0;
}

static int32_t busy_get(hal_gpio_s *g, bool *high)
{
    (void)g;
    if (busy_stuck) {
        *high = true;
    } else if (busy_reads_left > 0) {
        busy_reads_left--;
        *high = true;
    } else {
        *high = false;
    }
    return 0;
}

static int32_t rec_transfer(hal_spi_s *spi, const uint8_t *tx, uint8_t *rx, size_t len)
{
    (void)spi;
    (void)rx;
    for (size_t i = 0; i < len && rec.n < LOG_MAX; i++, rec.n++) {
        rec.byte[rec.n]    = tx[i];
        rec.is_data[rec.n] = dc.level;
    }
    return 0;
}

/* Index of the n-th (0-based) occurrence of command c in the log, or -1 */
static long find_cmd(uint8_t c, int n)
{
    for (size_t i = 0; i < rec.n; i++) {
        if (!rec.is_data[i] && rec.byte[i] == c && n-- == 0) {
            return (long)i;
        }
    }
    return -1;
}

/* Data bytes following the command at index i */
static size_t data_len_after(long i)
{
    size_t n = 0;
    for (size_t j = (size_t)i + 1; j < rec.n && rec.is_data[j]; j++) {
        n++;
    }
    return n;
}

void setUp(void)
{
    fake_time_reset();
    memset(&rec, 0, sizeof(rec));
    rec.spi.transfer = rec_transfer;
    dc  = (fake_pin_s){ .gpio = { .set = pin_set } };
    rst = (fake_pin_s){ .gpio = { .set = pin_set } };
    busy = (fake_pin_s){ .gpio = { .get = busy_get } };
    rst_pulses = 0;
    busy_reads_left = 0;
    busy_stuck = false;
    memset(frame, 0xFF, sizeof(frame));
    memset(prev, 0x00, sizeof(prev));
    TEST_ASSERT_EQUAL_INT32(0, ssd1680_init(&dev, &rec.spi, &dc.gpio, &rst.gpio, &busy.gpio));
}

void tearDown(void) {}

/* --- Tests --- */

static void test_init_binds_without_bus_traffic(void)
{
    TEST_ASSERT_EQUAL_size_t(0, rec.n);
    TEST_ASSERT_TRUE(rst.level);                    /* held out of reset */
}

static void test_init_null_args(void)
{
    TEST_ASSERT_EQUAL_INT32(-EINVAL, ssd1680_init(&dev, NULL, &dc.gpio, &rst.gpio, &busy.gpio));
    TEST_ASSERT_EQUAL_INT32(-EINVAL, ssd1680_init(&dev, &rec.spi, &dc.gpio, NULL, &busy.gpio));
}

static void test_power_on_resets_then_configures(void)
{
    busy_reads_left = 3;
    TEST_ASSERT_EQUAL_INT32(0, ssd1680_power_on(&dev));
    TEST_ASSERT_EQUAL_INT(1, rst_pulses);
    TEST_ASSERT_TRUE(rst.level);

    /* Software reset comes first, then the driver output: 295 gates */
    TEST_ASSERT_EQUAL_INT(0, find_cmd(0x12, 0));
    long drv = find_cmd(0x01, 0);
    TEST_ASSERT_TRUE(drv > 0);
    TEST_ASSERT_EQUAL_size_t(3, data_len_after(drv));
    TEST_ASSERT_EQUAL_HEX8(0x27, rec.byte[drv + 1]);
    TEST_ASSERT_EQUAL_HEX8(0x01, rec.byte[drv + 2]);

    /* RAM X window in bytes: 0..15 */
    long x = find_cmd(0x44, 0);
    TEST_ASSERT_EQUAL_HEX8(SSD1680_STRIDE - 1, rec.byte[x + 2]);
}

static void test_power_on_busy_stuck_times_out(void)
{
    busy_stuck = true;
    TEST_ASSERT_EQUAL_INT32(-ETIMEDOUT, ssd1680_power_on(&dev));
}

static void test_write_frame_fills_both_rams(void)
{
    TEST_ASSERT_EQUAL_INT32(0, ssd1680_write_frame(&dev, frame));
    long bw = find_cmd(0x24, 0);
    long red = find_cmd(0x26, 0);
    TEST_ASSERT_TRUE(bw >= 0 && red > bw);
    TEST_ASSERT_EQUAL_size_t(SSD1680_FRAME_BYTES, data_len_after(bw));
    TEST_ASSERT_EQUAL_size_t(SSD1680_FRAME_BYTES, data_len_after(red));
    TEST_ASSERT_EQUAL_HEX8(0xFF, rec.byte[red + 1]);
}

static void test_write_frames_sends_previous_to_red_ram(void)
{
    TEST_ASSERT_EQUAL_INT32(0, ssd1680_write_frames(&dev, frame, prev));
    long bw = find_cmd(0x24, 0);
    long red = find_cmd(0x26, 0);
    TEST_ASSERT_EQUAL_HEX8(0xFF, rec.byte[bw + 1]);
    TEST_ASSERT_EQUAL_HEX8(0x00, rec.byte[red + 1]);
    /* cursor homed before each RAM write */
    TEST_ASSERT_TRUE(find_cmd(0x4E, 1) >= 0 && find_cmd(0x4E, 1) < red);
}

static void test_refresh_modes(void)
{
    TEST_ASSERT_EQUAL_INT32(0, ssd1680_refresh_full(&dev));
    TEST_ASSERT_EQUAL_INT32(0, ssd1680_refresh_partial(&dev));
    long c0 = find_cmd(0x22, 0);
    long c1 = find_cmd(0x22, 1);
    TEST_ASSERT_EQUAL_HEX8(0xF7, rec.byte[c0 + 1]);
    TEST_ASSERT_EQUAL_HEX8(0xFC, rec.byte[c1 + 1]);
    TEST_ASSERT_TRUE(find_cmd(0x20, 1) > c1);       /* master activation after each */
}

static void test_sleep_keeps_ram(void)
{
    TEST_ASSERT_EQUAL_INT32(0, ssd1680_sleep(&dev));
    long s = find_cmd(0x10, 0);
    TEST_ASSERT_EQUAL_HEX8(0x01, rec.byte[s + 1]);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_init_binds_without_bus_traffic);
    RUN_TEST(test_init_null_args);
    RUN_TEST(test_power_on_resets_then_configures);
    RUN_TEST(test_power_on_busy_stuck_times_out);
    RUN_TEST(test_write_frame_fills_both_rams);
    RUN_TEST(test_write_frames_sends_previous_to_red_ram);
    RUN_TEST(test_refresh_modes);
    RUN_TEST(test_sleep_keeps_ram);
    return UNITY_END();
}
