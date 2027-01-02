/*
 * clock.h
 *
 * Wall clock and the time this unit last woke up, for the screen.
 *
 * There's no NTP: the 511 response carries the server's time
 * (ResponseTimestamp), and every good fetch sets the clock from it. The
 * C6 keeps counting through deep sleep, so after the first fetch the time
 * is known at once on later wakes; power loss (ship mode, a flat battery)
 * loses it until the next fetch.
 *
 * Local time is San Francisco's (CLOCK_TZ).
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2027 haleighv
 * SPDX-License-Identifier: MIT
 */
#ifndef CLOCK_H
#define CLOCK_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define CLOCK_TZ    "PST8PDT,M3.2.0,M11.1.0"

/* Early in app_main: time zone, and the wake time if the clock is set */
void clock_init(void);

/* A trusted UTC time (seconds). Sets the clock if it's off by more than a
 * few seconds, and fills in the wake time if it wasn't known. */
void clock_set_utc(int64_t utc);

bool    clock_valid(void);
int64_t clock_wake_utc(void);       /* 0 if unknown */

/* Local "h:mm" (12 hour, no AM/PM), "" if utc is 0 */
void clock_format_hm(int64_t utc, char *out, size_t cap);

#ifdef __cplusplus
}
#endif

#endif /* CLOCK_H */
