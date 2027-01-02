/*
 * clock.c
 *
 * See clock.h.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2027 haleighv
 * SPDX-License-Identifier: MIT
 */
#define LOG_TAG "clock"
#include "clock.h"
#include "log.h"

#include <stdio.h>
#include <stdlib.h>
#include <sys/time.h>
#include <time.h>

#include "esp_timer.h"

#define VALID_AFTER_UTC     1767225600LL    /* 2026-01-01: anything earlier is "never set" */
#define SET_IF_OFF_BY_S     5

static int64_t wake_utc;

static int64_t uptime_s(void)
{
    return esp_timer_get_time() / 1000000;
}

bool clock_valid(void)
{
    return (int64_t)time(NULL) >= VALID_AFTER_UTC;
}

void clock_init(void)
{
    setenv("TZ", CLOCK_TZ, 1);
    tzset();
    if (clock_valid()) {
        wake_utc = (int64_t)time(NULL) - uptime_s();
    }
}

void clock_set_utc(int64_t utc)
{
    if (utc < VALID_AFTER_UTC) {
        return;
    }
    int64_t now = (int64_t)time(NULL);
    if (llabs(now - utc) > SET_IF_OFF_BY_S) {
        struct timeval tv = { .tv_sec = (time_t)utc, .tv_usec = 0 };
        settimeofday(&tv, NULL);
        LOG_I("clock set from 511 (was off by %lld s)", (long long)(utc - now));
    }
    if (wake_utc == 0) {
        wake_utc = utc - uptime_s();
    }
}

int64_t clock_wake_utc(void)
{
    return wake_utc;
}

void clock_format_hm(int64_t utc, char *out, size_t cap)
{
    if (utc == 0) {
        out[0] = '\0';
        return;
    }
    time_t t = (time_t)utc;
    struct tm lt;
    localtime_r(&t, &lt);
    int h = lt.tm_hour % 12;
    snprintf(out, cap, "%d:%02d", h == 0 ? 12 : h, lt.tm_min);
}
