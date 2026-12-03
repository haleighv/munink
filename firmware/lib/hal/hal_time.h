/*
 * hal_time.h
 *
 * Delays and a millisecond clock for drivers. Bound at link time: the
 * port (or a host test) provides these two functions.
 *
 * Notes:
 * - hal_delay_ms() blocks the calling task and lets others run. It waits
 *   at least ms, possibly up to one scheduler tick longer.
 * - hal_uptime_ms() wraps after ~49 days; compare with subtraction.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#ifndef HAL_TIME_H
#define HAL_TIME_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

void     hal_delay_ms(uint32_t ms);
uint32_t hal_uptime_ms(void);

#ifdef __cplusplus
}
#endif

#endif /* HAL_TIME_H */
