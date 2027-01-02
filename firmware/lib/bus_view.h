/*
 * bus_view.h
 *
 * Draws the arrivals screen into a landscape framebuffer (296 x 128).
 * Portable (no HAL, no RTOS), so the layout is host-tested and can be
 * previewed without flashing.
 *
 *   +------+  9 min
 *   |  38  |
 *   +------+
 *   then 27, 47 min
 *   to Salesforce Transit Center
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#ifndef BUS_VIEW_H
#define BUS_VIEW_H

#include <stdint.h>

#include "fb.h"
#include "transit.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Draw arrivals. age_s is how long ago they were fetched, so minutes
 * stay right between fetches. Clears the screen first and sets the fb
 * to landscape. */
void bus_view_arrivals(fb_s *fb, const transit_arrivals_s *a, int64_t age_s);

/* A one or two line status screen instead ("Connecting...", errors).
 * detail may be NULL. */
void bus_view_message(fb_s *fb, const char *title, const char *detail);

/* Battery and wake time in the top-right corner, drawn over a screen
 * that's already there (arrivals or a message). battery_pct -1 and woke
 * NULL leave that line out. A line is skipped if the screen already has
 * something where it would go, so it never covers the arrivals. */
typedef struct {
    int         battery_pct;
    const char *woke;       /* e.g. "7:42" */
} bus_view_status_s;

void bus_view_status(fb_s *fb, const bus_view_status_s *st);

/* Setup mode instructions: join the ap_ssid network, then open url (a
 * captive portal usually opens it by itself). */
void bus_view_setup(fb_s *fb, const char *ap_ssid, const char *url);

#ifdef __cplusplus
}
#endif

#endif /* BUS_VIEW_H */
