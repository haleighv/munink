/*
 * test_charge_policy.c
 *
 * Charging temperature zones, hysteresis and the unreadable-sensor case.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#include "unity.h"
#include "charge_policy.h"

static charge_policy_s p;

void setUp(void)
{
    charge_policy_init(&p, 300, 4200);
}

void tearDown(void) {}

static void test_zones_from_cold_start(void)
{
    const struct { int32_t mc; charge_zone_t z; bool en; uint16_t ma; uint16_t mv; } cases[] = {
        { -5000, CHARGE_ZONE_COLD,   false, 150, 4200 },
        {     0, CHARGE_ZONE_COOL,   true,  150, 4200 },
        {  9999, CHARGE_ZONE_COOL,   true,  150, 4200 },
        { 10000, CHARGE_ZONE_NORMAL, true,  300, 4200 },
        { 44999, CHARGE_ZONE_NORMAL, true,  300, 4200 },
        { 45000, CHARGE_ZONE_WARM,   true,  150, 4100 },
        { 55000, CHARGE_ZONE_HOT,    false, 300, 4200 },
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        charge_policy_init(&p, 300, 4200);
        charge_decision_s d = charge_policy_update(&p, cases[i].mc, true);
        TEST_ASSERT_EQUAL_MESSAGE(cases[i].z, d.zone, charge_zone_name(cases[i].z));
        TEST_ASSERT_EQUAL(cases[i].en, d.enable);
        if (d.enable) {
            TEST_ASSERT_EQUAL_UINT16(cases[i].ma, d.current_ma);
            TEST_ASSERT_EQUAL_UINT16(cases[i].mv, d.voltage_mv);
        }
    }
}

static void test_hot_needs_hysteresis_to_resume(void)
{
    TEST_ASSERT_FALSE(charge_policy_update(&p, 56000, true).enable);
    TEST_ASSERT_EQUAL(CHARGE_ZONE_HOT, charge_policy_update(&p, 54000, true).zone);
    charge_decision_s d = charge_policy_update(&p, 52900, true);
    TEST_ASSERT_EQUAL(CHARGE_ZONE_WARM, d.zone);
    TEST_ASSERT_TRUE(d.enable);
    TEST_ASSERT_EQUAL(CHARGE_ZONE_WARM, charge_policy_update(&p, 44000, true).zone);
    TEST_ASSERT_EQUAL(CHARGE_ZONE_NORMAL, charge_policy_update(&p, 42900, true).zone);
}

static void test_cold_needs_hysteresis_to_resume(void)
{
    TEST_ASSERT_FALSE(charge_policy_update(&p, -1000, true).enable);
    TEST_ASSERT_EQUAL(CHARGE_ZONE_COLD, charge_policy_update(&p, 1000, true).zone);
    TEST_ASSERT_EQUAL(CHARGE_ZONE_COOL, charge_policy_update(&p, 2100, true).zone);
    TEST_ASSERT_EQUAL(CHARGE_ZONE_COOL, charge_policy_update(&p, 11000, true).zone);
    TEST_ASSERT_EQUAL(CHARGE_ZONE_NORMAL, charge_policy_update(&p, 12100, true).zone);
}

static void test_getting_worse_is_immediate(void)
{
    TEST_ASSERT_EQUAL(CHARGE_ZONE_NORMAL, charge_policy_update(&p, 30000, true).zone);
    TEST_ASSERT_EQUAL(CHARGE_ZONE_WARM, charge_policy_update(&p, 45000, true).zone);
    TEST_ASSERT_EQUAL(CHARGE_ZONE_HOT, charge_policy_update(&p, 55000, true).zone);
    charge_policy_init(&p, 300, 4200);
    TEST_ASSERT_EQUAL(CHARGE_ZONE_NORMAL, charge_policy_update(&p, 10000, true).zone);
    TEST_ASSERT_EQUAL(CHARGE_ZONE_COOL, charge_policy_update(&p, 9999, true).zone);
    TEST_ASSERT_EQUAL(CHARGE_ZONE_COLD, charge_policy_update(&p, -1, true).zone);
}

static void test_jump_across_zones(void)
{
    TEST_ASSERT_EQUAL(CHARGE_ZONE_HOT, charge_policy_update(&p, 60000, true).zone);
    TEST_ASSERT_EQUAL(CHARGE_ZONE_NORMAL, charge_policy_update(&p, 25000, true).zone);
    TEST_ASSERT_EQUAL(CHARGE_ZONE_COLD, charge_policy_update(&p, -10000, true).zone);
    TEST_ASSERT_EQUAL(CHARGE_ZONE_NORMAL, charge_policy_update(&p, 25000, true).zone);
}

static void test_unreadable_sensor_is_gentle(void)
{
    charge_decision_s d = charge_policy_update(&p, 0, false);
    TEST_ASSERT_EQUAL(CHARGE_ZONE_UNKNOWN, d.zone);
    TEST_ASSERT_TRUE(d.enable);
    TEST_ASSERT_EQUAL_UINT16(150, d.current_ma);
    TEST_ASSERT_EQUAL_UINT16(4100, d.voltage_mv);
    TEST_ASSERT_EQUAL(CHARGE_ZONE_NORMAL, charge_policy_update(&p, 25000, true).zone);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_zones_from_cold_start);
    RUN_TEST(test_hot_needs_hysteresis_to_resume);
    RUN_TEST(test_cold_needs_hysteresis_to_resume);
    RUN_TEST(test_getting_worse_is_immediate);
    RUN_TEST(test_jump_across_zones);
    RUN_TEST(test_unreadable_sensor_is_gentle);
    return UNITY_END();
}
