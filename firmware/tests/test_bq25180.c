/*
 * test_bq25180.c
 *
 * BQ25180 driver against a fake register file on a fake I2C bus.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#include "unity.h"
#include "bq25180.h"
#include "fake_i2c.h"

static fake_i2c_s      bus;
static fake_i2c_part_s part;
static bq25180_s       dev;

/* Datasheet reset values */
static void reset_values(void)
{
    part.regs[BQ25180_REG_VBAT_CTRL]   = 0x46;
    part.regs[BQ25180_REG_ICHG_CTRL]   = 0x05;
    part.regs[BQ25180_REG_CHARGECTRL0] = 0x2C;
    part.regs[BQ25180_REG_CHARGECTRL1] = 0x56;
    part.regs[BQ25180_REG_IC_CTRL]     = 0x84;
    part.regs[BQ25180_REG_TMR_ILIM]    = 0x4D;
    part.regs[BQ25180_REG_SHIP_RST]    = 0x11;
    part.regs[BQ25180_REG_SYS_REG]     = 0x40;
    part.regs[BQ25180_REG_TS_CONTROL]  = 0x00;
    part.regs[BQ25180_REG_MASK_ID]     = 0xC0;
}

void setUp(void)
{
    fake_i2c_init(&bus);
    fake_i2c_add(&bus, &part, BQ25180_ADDR, false);
    reset_values();
    TEST_ASSERT_EQUAL_INT32(0, bq25180_init(&dev, &bus.hal));
}

void tearDown(void) {}

static void test_init_checks_device_id(void)
{
    part.regs[BQ25180_REG_MASK_ID] = 0xC3;
    TEST_ASSERT_EQUAL_INT32(-ENODEV, bq25180_init(&dev, &bus.hal));
    bus.fail_with = -EIO;
    TEST_ASSERT_EQUAL_INT32(-EIO, bq25180_init(&dev, &bus.hal));
    TEST_ASSERT_EQUAL_INT32(-EINVAL, bq25180_init(NULL, &bus.hal));
}

static void test_init_writes_nothing(void)
{
    TEST_ASSERT_EQUAL_INT(0, part.writes);
}

static void test_charge_current_codes(void)
{
    TEST_ASSERT_EQUAL_UINT8(0, bq25180_ichg_ma_to_code(5));
    TEST_ASSERT_EQUAL_UINT8(30, bq25180_ichg_ma_to_code(35));
    TEST_ASSERT_EQUAL_UINT8(31, bq25180_ichg_ma_to_code(40));
    TEST_ASSERT_EQUAL_UINT8(57, bq25180_ichg_ma_to_code(300));
    TEST_ASSERT_EQUAL_UINT8(127, bq25180_ichg_ma_to_code(1000));
    TEST_ASSERT_EQUAL_UINT16(10, bq25180_ichg_code_to_ma(5));
    TEST_ASSERT_EQUAL_UINT16(300, bq25180_ichg_code_to_ma(57));
    TEST_ASSERT_EQUAL_UINT16(1000, bq25180_ichg_code_to_ma(127));
}

static void test_set_charge_current_keeps_disable_bit(void)
{
    part.regs[BQ25180_REG_ICHG_CTRL] = 0x80 | 5;
    TEST_ASSERT_EQUAL_INT32(0, bq25180_set_charge_current_ma(&dev, 300));
    TEST_ASSERT_EQUAL_HEX8(0x80 | 57, part.regs[BQ25180_REG_ICHG_CTRL]);
    uint16_t ma;
    TEST_ASSERT_EQUAL_INT32(0, bq25180_get_charge_current_ma(&dev, &ma));
    TEST_ASSERT_EQUAL_UINT16(300, ma);
    TEST_ASSERT_EQUAL_INT32(-EINVAL, bq25180_set_charge_current_ma(&dev, 1001));
}

static void test_charging_enable_disable(void)
{
    TEST_ASSERT_EQUAL_INT32(0, bq25180_set_charging(&dev, false));
    TEST_ASSERT_EQUAL_HEX8(0x85, part.regs[BQ25180_REG_ICHG_CTRL]);
    TEST_ASSERT_EQUAL_INT32(0, bq25180_set_charging(&dev, true));
    TEST_ASSERT_EQUAL_HEX8(0x05, part.regs[BQ25180_REG_ICHG_CTRL]);
}

static void test_charge_voltage(void)
{
    TEST_ASSERT_EQUAL_INT32(0, bq25180_set_charge_voltage_mv(&dev, 4100));
    TEST_ASSERT_EQUAL_HEX8(60, part.regs[BQ25180_REG_VBAT_CTRL]);
    uint16_t mv;
    TEST_ASSERT_EQUAL_INT32(0, bq25180_get_charge_voltage_mv(&dev, &mv));
    TEST_ASSERT_EQUAL_UINT16(4100, mv);
    TEST_ASSERT_EQUAL_INT32(-EINVAL, bq25180_set_charge_voltage_mv(&dev, 4700));
}

static void test_read_status_decodes(void)
{
    part.regs[BQ25180_REG_STAT0] = 0x20 | 0x01;         /* constant current, input good */
    part.regs[BQ25180_REG_STAT1] = 0x40 | 0x10 | 0x02;  /* BUVLO, TS cool, wake1 */
    bq25180_status_s st;
    TEST_ASSERT_EQUAL_INT32(0, bq25180_read_status(&dev, &st));
    TEST_ASSERT_EQUAL(BQ25180_CHARGE_CONSTANT_CURRENT, st.charge);
    TEST_ASSERT_TRUE(st.input_good);
    TEST_ASSERT_TRUE(st.battery_uvlo);
    TEST_ASSERT_EQUAL(BQ25180_TS_COOL, st.ts_zone);
    TEST_ASSERT_TRUE(st.wake1);
    TEST_ASSERT_FALSE(st.wake2);
    TEST_ASSERT_FALSE(st.input_overvoltage);
}

static void test_read_flags_decodes(void)
{
    part.regs[BQ25180_REG_FLAG0] = 0x81;
    bq25180_flags_s f;
    TEST_ASSERT_EQUAL_INT32(0, bq25180_read_flags(&dev, &f));
    TEST_ASSERT_TRUE(f.ts_fault);
    TEST_ASSERT_TRUE(f.battery_overcurrent);
    TEST_ASSERT_FALSE(f.battery_uvlo);
}

static void test_input_limit_rounds_down(void)
{
    TEST_ASSERT_EQUAL_INT32(0, bq25180_set_input_current_limit_ma(&dev, 450));
    TEST_ASSERT_EQUAL_HEX8(0x48 | 4, part.regs[BQ25180_REG_TMR_ILIM]);
    TEST_ASSERT_EQUAL_INT32(0, bq25180_set_input_current_limit_ma(&dev, 1100));
    uint16_t ma;
    TEST_ASSERT_EQUAL_INT32(0, bq25180_get_input_current_limit_ma(&dev, &ma));
    TEST_ASSERT_EQUAL_UINT16(1100, ma);
    TEST_ASSERT_EQUAL_INT32(-EINVAL, bq25180_set_input_current_limit_ma(&dev, 49));
}

static void test_watchdog_off(void)
{
    TEST_ASSERT_EQUAL_INT32(0, bq25180_set_watchdog(&dev, BQ25180_WATCHDOG_OFF));
    TEST_ASSERT_EQUAL_HEX8(0x87, part.regs[BQ25180_REG_IC_CTRL]);
}

static void test_battery_uvlo_codes(void)
{
    TEST_ASSERT_EQUAL_INT32(0, bq25180_set_battery_uvlo_mv(&dev, 2800));
    TEST_ASSERT_EQUAL_HEX8(3, (part.regs[BQ25180_REG_CHARGECTRL1] >> 3) & 7);
    TEST_ASSERT_EQUAL_INT32(0, bq25180_set_battery_uvlo_mv(&dev, 2000));
    TEST_ASSERT_EQUAL_HEX8(7, (part.regs[BQ25180_REG_CHARGECTRL1] >> 3) & 7);
    TEST_ASSERT_EQUAL_HEX8(0x56 & 0xC7, part.regs[BQ25180_REG_CHARGECTRL1] & 0xC7);   /* rest unchanged */
}

static void test_interrupt_masks(void)
{
    TEST_ASSERT_EQUAL_INT32(0, bq25180_set_interrupts(&dev, BQ25180_INT_CHARGE_STATUS | BQ25180_INT_POWER_GOOD));
    TEST_ASSERT_EQUAL_HEX8(0x03, part.regs[BQ25180_REG_CHARGECTRL1] & 0x07);    /* ILIM, VDPM masked */
    TEST_ASSERT_EQUAL_HEX8(0xE0, part.regs[BQ25180_REG_MASK_ID] & 0xF0);        /* TS, TREG, BAT masked */
}

static void test_button_config(void)
{
    TEST_ASSERT_EQUAL_INT32(0, bq25180_set_button(&dev, true, 1000, 3000, 5, BQ25180_LONG_PRESS_HW_RESET, false));
    TEST_ASSERT_EQUAL_HEX8(0x08 | 0x04 | 0x02 | 0x01, part.regs[BQ25180_REG_SHIP_RST]);
    TEST_ASSERT_EQUAL_HEX8(0x00, part.regs[BQ25180_REG_TMR_ILIM] & 0xE0);
    TEST_ASSERT_EQUAL_INT32(-EINVAL, bq25180_set_button(&dev, true, 500, 3000, 5, BQ25180_LONG_PRESS_NONE, false));
}

static void test_ship_mode_keeps_button_bits(void)
{
    TEST_ASSERT_EQUAL_INT32(0, bq25180_enter_ship_mode(&dev));
    TEST_ASSERT_EQUAL_HEX8(0x40 | 0x11, part.regs[BQ25180_REG_SHIP_RST]);
}

static void test_ts_thresholds(void)
{
    TEST_ASSERT_EQUAL_INT32(0, bq25180_set_ts_thresholds(&dev, 45, -3, false, true, true, false));
    TEST_ASSERT_EQUAL_HEX8(0xC0 | 0x30 | 0x08 | 0x02, part.regs[BQ25180_REG_TS_CONTROL]);
    TEST_ASSERT_EQUAL_INT32(-EINVAL, bq25180_set_ts_thresholds(&dev, 70, 0, true, true, false, false));
}

static void test_sys_voltage(void)
{
    TEST_ASSERT_EQUAL_INT32(0, bq25180_set_sys_voltage_mv(&dev, 4600));
    TEST_ASSERT_EQUAL_HEX8(3 << 5, part.regs[BQ25180_REG_SYS_REG] & 0xE0);
    TEST_ASSERT_EQUAL_INT32(0, bq25180_set_sys_voltage_mv(&dev, BQ25180_SYS_PASS_THROUGH));
    TEST_ASSERT_EQUAL_HEX8(7 << 5, part.regs[BQ25180_REG_SYS_REG] & 0xE0);
    TEST_ASSERT_EQUAL_INT32(-EINVAL, bq25180_set_sys_voltage_mv(&dev, 4000));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_init_checks_device_id);
    RUN_TEST(test_init_writes_nothing);
    RUN_TEST(test_charge_current_codes);
    RUN_TEST(test_set_charge_current_keeps_disable_bit);
    RUN_TEST(test_charging_enable_disable);
    RUN_TEST(test_charge_voltage);
    RUN_TEST(test_read_status_decodes);
    RUN_TEST(test_read_flags_decodes);
    RUN_TEST(test_input_limit_rounds_down);
    RUN_TEST(test_watchdog_off);
    RUN_TEST(test_battery_uvlo_codes);
    RUN_TEST(test_interrupt_masks);
    RUN_TEST(test_button_config);
    RUN_TEST(test_ship_mode_keeps_button_bits);
    RUN_TEST(test_ts_thresholds);
    RUN_TEST(test_sys_voltage);
    return UNITY_END();
}
