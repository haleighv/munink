/*
 * test_config.c
 *
 * Settings validation and storage, against an in-memory store.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#include "unity.h"
#include "config.h"
#include "fake_kvs.h"

#include <string.h>

static fake_kvs_s kvs;
static config_s   cfg;

void setUp(void)
{
    fake_kvs_init(&kvs);
    memset(&cfg, 0xA5, sizeof(cfg));               /* load must clear it */
}

void tearDown(void) {}

static void test_empty_store_loads_empty_and_incomplete(void)
{
    TEST_ASSERT_EQUAL_INT32(0, config_load(&kvs.hal, &cfg));
    for (int k = 0; k < CONFIG_KEY_COUNT; k++) {
        TEST_ASSERT_EQUAL_STRING("", config_get(&cfg, (config_key_t)k));
    }
    TEST_ASSERT_FALSE(config_is_complete(&cfg));
}

static void test_set_then_load_round_trips(void)
{
    config_load(&kvs.hal, &cfg);
    TEST_ASSERT_EQUAL_INT32(0, config_set(&kvs.hal, &cfg, CONFIG_WIFI_SSID, "Home Net"));
    TEST_ASSERT_EQUAL_INT32(0, config_set(&kvs.hal, &cfg, CONFIG_WIFI_PASS, "correct horse"));
    TEST_ASSERT_EQUAL_INT32(0, config_set(&kvs.hal, &cfg, CONFIG_API_KEY, "1234abcd-ef56-7890"));
    TEST_ASSERT_EQUAL_INT32(0, config_set(&kvs.hal, &cfg, CONFIG_STOP_CODE, "12345"));
    TEST_ASSERT_TRUE(config_is_complete(&cfg));

    config_s again;
    TEST_ASSERT_EQUAL_INT32(0, config_load(&kvs.hal, &again));
    TEST_ASSERT_EQUAL_STRING("Home Net", again.wifi_ssid);
    TEST_ASSERT_EQUAL_STRING("correct horse", again.wifi_pass);
    TEST_ASSERT_EQUAL_STRING("12345", again.stop_code);
    TEST_ASSERT_EQUAL_STRING("", again.serial);
}

static void test_open_network_needs_no_password(void)
{
    config_load(&kvs.hal, &cfg);
    config_set(&kvs.hal, &cfg, CONFIG_WIFI_SSID, "Cafe");
    config_set(&kvs.hal, &cfg, CONFIG_API_KEY, "k");
    config_set(&kvs.hal, &cfg, CONFIG_STOP_CODE, "15551");
    TEST_ASSERT_TRUE(config_is_complete(&cfg));
}

static void test_invalid_values_rejected_and_not_stored(void)
{
    config_load(&kvs.hal, &cfg);
    TEST_ASSERT_EQUAL_INT32(-EINVAL, config_set(&kvs.hal, &cfg, CONFIG_STOP_CODE, "16a29"));
    TEST_ASSERT_EQUAL_INT32(-EINVAL, config_set(&kvs.hal, &cfg, CONFIG_WIFI_PASS, "short"));
    TEST_ASSERT_EQUAL_INT32(-EINVAL, config_set(&kvs.hal, &cfg, CONFIG_WIFI_SSID, ""));
    TEST_ASSERT_EQUAL_INT32(-EINVAL, config_set(&kvs.hal, &cfg, CONFIG_API_KEY, "has space"));
    TEST_ASSERT_EQUAL_INT(0, kvs.sets);
    TEST_ASSERT_EQUAL_STRING("", cfg.stop_code);
}

static void test_check_messages(void)
{
    TEST_ASSERT_NULL(config_check(CONFIG_WIFI_SSID, "a"));
    TEST_ASSERT_NULL(config_check(CONFIG_WIFI_SSID, "0123456789abcdef0123456789abcdef"));       /* 32 */
    TEST_ASSERT_NOT_NULL(config_check(CONFIG_WIFI_SSID, "0123456789abcdef0123456789abcdefX"));  /* 33 */
    TEST_ASSERT_NULL(config_check(CONFIG_WIFI_PASS, ""));
    TEST_ASSERT_NULL(config_check(CONFIG_WIFI_PASS, "12345678"));
    TEST_ASSERT_NOT_NULL(config_check(CONFIG_WIFI_PASS, "1234567"));
    TEST_ASSERT_NULL(config_check(CONFIG_WIFI_PASS,
                     "00112233445566778899aabbccddeeff00112233445566778899aabbccddeeff"));    /* 64 hex */
    TEST_ASSERT_NOT_NULL(config_check(CONFIG_WIFI_PASS,
                     "00112233445566778899aabbccddeeff00112233445566778899aabbccddeefg"));    /* 64, not hex */
    TEST_ASSERT_NOT_NULL(config_check(CONFIG_STOP_CODE, "123456789"));
    TEST_ASSERT_NULL(config_check(CONFIG_SERIAL, "MUN-1A2B3C"));
}

static void test_clear_removes_key(void)
{
    config_load(&kvs.hal, &cfg);
    config_set(&kvs.hal, &cfg, CONFIG_STOP_CODE, "12345");
    TEST_ASSERT_EQUAL_INT32(0, config_clear(&kvs.hal, &cfg, CONFIG_STOP_CODE));
    TEST_ASSERT_EQUAL_STRING("", cfg.stop_code);
    config_load(&kvs.hal, &cfg);
    TEST_ASSERT_EQUAL_STRING("", cfg.stop_code);
}

static void test_bad_stored_value_loads_as_empty(void)
{
    hal_kvs_set(&kvs.hal, "stop_code", "12ab");
    hal_kvs_set(&kvs.hal, "wifi_ssid", "ok");
    TEST_ASSERT_EQUAL_INT32(-EINVAL, config_load(&kvs.hal, &cfg));
    TEST_ASSERT_EQUAL_STRING("", cfg.stop_code);
    TEST_ASSERT_EQUAL_STRING("ok", cfg.wifi_ssid);         /* the rest still loads */
}

static void test_oversized_stored_value_loads_as_empty(void)
{
    hal_kvs_set(&kvs.hal, "stop_code", "1234567890");      /* 10 > 8 digits */
    TEST_ASSERT_EQUAL_INT32(-ENOSPC, config_load(&kvs.hal, &cfg));
    TEST_ASSERT_EQUAL_STRING("", cfg.stop_code);
}

static void test_store_error_passes_through(void)
{
    config_load(&kvs.hal, &cfg);
    kvs.fail_with = -EIO;
    TEST_ASSERT_EQUAL_INT32(-EIO, config_set(&kvs.hal, &cfg, CONFIG_STOP_CODE, "12345"));
    TEST_ASSERT_EQUAL_STRING("", cfg.stop_code);           /* cache untouched on failure */
}

static void test_key_names(void)
{
    config_key_t k;
    TEST_ASSERT_TRUE(config_key_from_name("api_key", &k));
    TEST_ASSERT_EQUAL_INT(CONFIG_API_KEY, k);
    TEST_ASSERT_FALSE(config_key_from_name("nope", &k));
    TEST_ASSERT_TRUE(config_key_is_secret(CONFIG_WIFI_PASS));
    TEST_ASSERT_FALSE(config_key_is_secret(CONFIG_STOP_CODE));
    for (int i = 0; i < CONFIG_KEY_COUNT; i++) {
        TEST_ASSERT_TRUE(strlen(config_key_name((config_key_t)i)) <= HAL_KVS_KEY_MAX);
    }
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_empty_store_loads_empty_and_incomplete);
    RUN_TEST(test_set_then_load_round_trips);
    RUN_TEST(test_open_network_needs_no_password);
    RUN_TEST(test_invalid_values_rejected_and_not_stored);
    RUN_TEST(test_check_messages);
    RUN_TEST(test_clear_removes_key);
    RUN_TEST(test_bad_stored_value_loads_as_empty);
    RUN_TEST(test_oversized_stored_value_loads_as_empty);
    RUN_TEST(test_store_error_passes_through);
    RUN_TEST(test_key_names);
    return UNITY_END();
}
