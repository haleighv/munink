/*
 * fake_time.c
 *
 * hal_time.h for host tests: delays advance a fake clock instantly.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#include "fake_time.h"

static uint32_t now_ms;
static uint32_t delayed_ms;

void hal_delay_ms(uint32_t ms)
{
    now_ms += ms;
    delayed_ms += ms;
}

uint32_t hal_uptime_ms(void)
{
    return now_ms;
}

void fake_time_reset(void)
{
    now_ms = 0;
    delayed_ms = 0;
}

uint32_t fake_time_delayed_ms(void)
{
    return delayed_ms;
}
