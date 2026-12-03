/*
 * fake_time.h
 *
 * Host-test implementation of hal_time.h. hal_delay_ms() returns at once
 * and moves the fake clock forward, so timeouts run instantly.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#ifndef FAKE_TIME_H
#define FAKE_TIME_H

#include <stdint.h>
#include "hal_time.h"

/* Clock back to 0 */
void fake_time_reset(void);

/* Total of all hal_delay_ms() calls since the last reset */
uint32_t fake_time_delayed_ms(void);

#endif /* FAKE_TIME_H */
