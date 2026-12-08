/*
 * test_form.c
 *
 * Form field decoding and HTML escaping for the setup page.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#include "unity.h"
#include "form.h"

void setUp(void) {}
void tearDown(void) {}

static void test_get_fields(void)
{
    const char *body = "ssid=My+Home%21&pass=p%26ss%3Dword&stop=12345";
    char out[32];
    TEST_ASSERT_TRUE(form_get(body, "ssid", out, sizeof(out)));
    TEST_ASSERT_EQUAL_STRING("My Home!", out);
    TEST_ASSERT_TRUE(form_get(body, "pass", out, sizeof(out)));
    TEST_ASSERT_EQUAL_STRING("p&ss=word", out);
    TEST_ASSERT_TRUE(form_get(body, "stop", out, sizeof(out)));
    TEST_ASSERT_EQUAL_STRING("12345", out);
}

static void test_get_matches_whole_names(void)
{
    char out[16];
    TEST_ASSERT_TRUE(form_get("ssid2=x&ssid=y", "ssid", out, sizeof(out)));
    TEST_ASSERT_EQUAL_STRING("y", out);
    TEST_ASSERT_FALSE(form_get("ssid2=x", "ssid", out, sizeof(out)));
}

static void test_get_empty_value(void)
{
    char out[16] = "junk";
    TEST_ASSERT_TRUE(form_get("pass=&ssid=a", "pass", out, sizeof(out)));
    TEST_ASSERT_EQUAL_STRING("", out);
}

static void test_get_rejects_bad_input(void)
{
    char out[4];
    TEST_ASSERT_FALSE(form_get("a=%2", "a", out, sizeof(out)));         /* truncated escape */
    TEST_ASSERT_FALSE(form_get("a=%zz", "a", out, sizeof(out)));        /* not hex */
    TEST_ASSERT_FALSE(form_get("a=x%00y", "a", out, sizeof(out)));      /* embedded NUL */
    TEST_ASSERT_FALSE(form_get("a=toolong", "a", out, sizeof(out)));    /* doesn't fit */
    TEST_ASSERT_EQUAL_STRING("", out);
}

static void test_escape(void)
{
    char out[64];
    TEST_ASSERT_TRUE(form_html_escape("<\"Tom & Jerry's\">", out, sizeof(out)));
    TEST_ASSERT_EQUAL_STRING("&lt;&quot;Tom &amp; Jerry&#39;s&quot;&gt;", out);
}

static void test_escape_too_small(void)
{
    char out[6];
    TEST_ASSERT_FALSE(form_html_escape("a&b", out, sizeof(out)));       /* needs 8 */
    TEST_ASSERT_EQUAL_STRING("", out);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_get_fields);
    RUN_TEST(test_get_matches_whole_names);
    RUN_TEST(test_get_empty_value);
    RUN_TEST(test_get_rejects_bad_input);
    RUN_TEST(test_escape);
    RUN_TEST(test_escape_too_small);
    return UNITY_END();
}
