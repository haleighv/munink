/*
 * test_max17048.c
 *
 * MAX17048 driver against a fake register file (16-bit registers at even
 * addresses, MSB first) on a fake I2C bus.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#include "unity.h"
#include "max17048.h"
#include "fake_i2c.h"
#include "fake_time.h"

static fake_i2c_s      bus;
static fake_i2c_part_s part;
static max17048_s      dev;

static void put16(uint8_t reg, uint16_t v)
{
    part.regs[reg] = (uint8_t)(v >> 8);
    part.regs[reg + 1] = (uint8_t)v;
}

static uint16_t get16(uint8_t reg)
{
    return (uint16_t)((part.regs[reg] << 8) | part.regs[reg + 1]);
}

void setUp(void)
{
    fake_time_reset();
    fake_i2c_init(&bus);
    fake_i2c_add(&bus, &part, MAX17048_ADDR, false);
    put16(MAX17048_REG_VERSION, 0x0012);
    put16(MAX17048_REG_CONFIG, 0x971C);
    put16(MAX17048_REG_HIBRT, 0x8030);
    put16(MAX17048_REG_VALRT, 0x00FF);
    put16(MAX17048_REG_VRESET_ID, 0x9600);
    TEST_ASSERT_EQUAL_INT32(0, max17048_init(&dev, &bus.hal));
}

void tearDown(void) {}

static void test_init_checks_version(void)
{
    put16(MAX17048_REG_VERSION, 0x0022);
    TEST_ASSERT_EQUAL_INT32(-ENODEV, max17048_init(&dev, &bus.hal));
}

static void test_voltage(void)
{
    put16(MAX17048_REG_VCELL, 51200);           /* 51200 * 78.125 uV = 4.000 V */
    uint16_t mv;
    uint32_t uv;
    TEST_ASSERT_EQUAL_INT32(0, max17048_read_voltage_mv(&dev, &mv));
    TEST_ASSERT_EQUAL_UINT16(4000, mv);
    TEST_ASSERT_EQUAL_INT32(0, max17048_read_voltage_uv(&dev, &uv));
    TEST_ASSERT_EQUAL_UINT32(4000000, uv);
    put16(MAX17048_REG_VCELL, 0xFFFF);          /* full scale must not overflow 32 bits */
    TEST_ASSERT_EQUAL_INT32(0, max17048_read_voltage_uv(&dev, &uv));
    TEST_ASSERT_EQUAL_UINT32(5119921, uv);
}

static void test_soc(void)
{
    put16(MAX17048_REG_SOC, 0x4280);            /* 66.5 % */
    uint16_t soc;
    uint8_t pct;
    TEST_ASSERT_EQUAL_INT32(0, max17048_read_soc(&dev, &soc));
    TEST_ASSERT_EQUAL_UINT16(6650, soc);
    TEST_ASSERT_EQUAL_INT32(0, max17048_read_soc_percent(&dev, &pct));
    TEST_ASSERT_EQUAL_UINT8(67, pct);
    put16(MAX17048_REG_SOC, 0x6500);            /* 101 %: capped */
    TEST_ASSERT_EQUAL_INT32(0, max17048_read_soc_percent(&dev, &pct));
    TEST_ASSERT_EQUAL_UINT8(100, pct);
}

static void test_charge_rate_is_signed(void)
{
    int32_t r;
    put16(MAX17048_REG_CRATE, (uint16_t)(int16_t)-10);     /* -2.08 %/h */
    TEST_ASSERT_EQUAL_INT32(0, max17048_read_charge_rate(&dev, &r));
    TEST_ASSERT_EQUAL_INT32(-208, r);
}

static void test_empty_alert_keeps_rcomp(void)
{
    TEST_ASSERT_EQUAL_INT32(0, max17048_set_empty_alert_percent(&dev, 10));
    TEST_ASSERT_EQUAL_HEX16(0x9700 | (32 - 10), get16(MAX17048_REG_CONFIG));
    TEST_ASSERT_EQUAL_INT32(-EINVAL, max17048_set_empty_alert_percent(&dev, 33));
}

static void test_voltage_alert_window(void)
{
    TEST_ASSERT_EQUAL_INT32(0, max17048_set_voltage_alert_mv(&dev, 3400, 4300));
    TEST_ASSERT_EQUAL_HEX16((170 << 8) | 215, get16(MAX17048_REG_VALRT));
    TEST_ASSERT_EQUAL_INT32(-EINVAL, max17048_set_voltage_alert_mv(&dev, 4300, 3400));
}

static void test_temperature_compensation(void)
{
    TEST_ASSERT_EQUAL_INT32(0, max17048_compensate_temperature(&dev, 30000, MAX17048_RCOMP0_DEFAULT,
                                                               MAX17048_TEMPCO_UP_X100, MAX17048_TEMPCO_DOWN_X100));
    TEST_ASSERT_EQUAL_HEX8(0x97 - 5, part.regs[MAX17048_REG_CONFIG]);
    TEST_ASSERT_EQUAL_INT32(0, max17048_compensate_temperature(&dev, 10000, MAX17048_RCOMP0_DEFAULT,
                                                               MAX17048_TEMPCO_UP_X100, MAX17048_TEMPCO_DOWN_X100));
    TEST_ASSERT_EQUAL_HEX8(0x97 + 50, part.regs[MAX17048_REG_CONFIG]);
    TEST_ASSERT_EQUAL_HEX8(0x1C, part.regs[MAX17048_REG_CONFIG + 1]);     /* low byte kept */
}

static void test_alerts_read_and_clear(void)
{
    put16(MAX17048_REG_STATUS, 0x0400 | 0x1000);        /* VL and HD */
    put16(MAX17048_REG_CONFIG, 0x973C);                 /* ALRT set */
    uint8_t causes;
    TEST_ASSERT_EQUAL_INT32(0, max17048_read_alerts(&dev, &causes));
    TEST_ASSERT_EQUAL_HEX8(MAX17048_ALERT_VOLTAGE_LOW | MAX17048_ALERT_SOC_LOW, causes);
    TEST_ASSERT_EQUAL_INT32(0, max17048_clear_alerts(&dev, MAX17048_ALERT_ALL));
    TEST_ASSERT_EQUAL_HEX16(0x0000, get16(MAX17048_REG_STATUS));
    TEST_ASSERT_EQUAL_HEX16(0x971C, get16(MAX17048_REG_CONFIG));
}

static void test_hibernate_settings(void)
{
    TEST_ASSERT_EQUAL_INT32(0, max17048_hibernate_always(&dev));
    TEST_ASSERT_EQUAL_HEX16(0xFFFF, get16(MAX17048_REG_HIBRT));
    TEST_ASSERT_EQUAL_INT32(0, max17048_set_hibernate(&dev, 2662, 60000));   /* the 0x8030 default */
    TEST_ASSERT_EQUAL_HEX16(0x8030, get16(MAX17048_REG_HIBRT));
}

/* --- Custom model: the fake gauge locks its model registers, reads OCV as
 * 0xFFFF while locked, and when locked again after a test OCV with the
 * full table written, lands SOC where the model says. --- */

static bool     unlocked, unlock_ignored, bad_model;
static uint16_t shadow_ocv = 0xD000;
static int      table_bytes;

static const max17048_model_s model = {
    .table = { 0xA0, 0x01 },
    .rcomp_seg = 0x0100,
    .ocv_test = 0xE320,
    .soc_check_a = 104,
    .soc_check_b = 106,
    .bits = 19,
};

static void model_on_write(fake_i2c_part_s *p, uint8_t reg)
{
    if (reg == 0x3F) {
        bool was = unlocked;
        unlocked = !unlock_ignored && get16(0x3E) == 0x4A57;
        if (was && !unlocked && shadow_ocv == model.ocv_test && table_bytes >= 64) {
            put16(MAX17048_REG_SOC, (uint16_t)((bad_model ? 90 : 105) << 8));
        }
        if (!was && unlocked) {
            table_bytes = 0;
        }
    } else if (reg == 0x0F && unlocked) {
        shadow_ocv = get16(0x0E);
    } else if (reg >= 0x40 && reg <= 0x7F && unlocked) {
        table_bytes++;
    }
    (void)p;
}

static void model_on_read(fake_i2c_part_s *p, uint8_t reg)
{
    if (reg == 0x0E) {
        put16(0x0E, unlocked ? shadow_ocv : 0xFFFF);
    }
    (void)p;
}

static void model_setup(void)
{
    unlocked = unlock_ignored = bad_model = false;
    shadow_ocv = 0xD000;
    table_bytes = 0;
    part.on_write = model_on_write;
    part.on_read = model_on_read;
}

static void test_load_model_restores_everything(void)
{
    model_setup();
    TEST_ASSERT_EQUAL_INT32(0, max17048_load_model(&dev, &model));
    TEST_ASSERT_FALSE(unlocked);
    TEST_ASSERT_EQUAL_HEX16(0xD000, shadow_ocv);
    TEST_ASSERT_EQUAL_HEX16(0x971C, get16(MAX17048_REG_CONFIG));
    TEST_ASSERT_EQUAL_HEX16(0x8030, get16(MAX17048_REG_HIBRT));
    TEST_ASSERT_EQUAL_HEX16(0x0100, get16(0x9E));                  /* RCOMPSeg to the last word */
    TEST_ASSERT_EQUAL_HEX16(0xA001, get16(0x40));
    put16(MAX17048_REG_SOC, 0x8000);                               /* 19-bit: 64 % */
    uint16_t soc;
    TEST_ASSERT_EQUAL_INT32(0, max17048_read_soc(&dev, &soc));
    TEST_ASSERT_EQUAL_UINT16(6400, soc);
}

static void test_load_model_reports_a_bad_check(void)
{
    model_setup();
    bad_model = true;
    TEST_ASSERT_EQUAL_INT32(-EBADMSG, max17048_load_model(&dev, &model));
    TEST_ASSERT_FALSE(unlocked);
    TEST_ASSERT_EQUAL_HEX16(0xD000, shadow_ocv);
    put16(MAX17048_REG_SOC, 0x4000);                               /* still 18-bit */
    uint16_t soc;
    TEST_ASSERT_EQUAL_INT32(0, max17048_read_soc(&dev, &soc));
    TEST_ASSERT_EQUAL_UINT16(6400, soc);
}

static void test_load_model_needs_unlock(void)
{
    model_setup();
    unlock_ignored = true;
    TEST_ASSERT_EQUAL_INT32(-EIO, max17048_load_model(&dev, &model));
    max17048_model_s bad = model;
    bad.bits = 17;
    TEST_ASSERT_EQUAL_INT32(-EINVAL, max17048_load_model(&dev, &bad));
}

static void test_quick_start(void)
{
    TEST_ASSERT_EQUAL_INT32(0, max17048_quick_start(&dev));
    TEST_ASSERT_EQUAL_HEX16(0x4000, get16(MAX17048_REG_MODE));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_init_checks_version);
    RUN_TEST(test_voltage);
    RUN_TEST(test_soc);
    RUN_TEST(test_charge_rate_is_signed);
    RUN_TEST(test_empty_alert_keeps_rcomp);
    RUN_TEST(test_voltage_alert_window);
    RUN_TEST(test_temperature_compensation);
    RUN_TEST(test_alerts_read_and_clear);
    RUN_TEST(test_hibernate_settings);
    RUN_TEST(test_quick_start);
    RUN_TEST(test_load_model_restores_everything);
    RUN_TEST(test_load_model_reports_a_bad_check);
    RUN_TEST(test_load_model_needs_unlock);
    return UNITY_END();
}
