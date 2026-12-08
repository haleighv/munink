/*
 * task_setup.h
 *
 * Setup mode task: an open access point (munink-XXXX), a DNS server that
 * answers every name with our own address (so phones pop up the page by
 * themselves), and a web form for Wi-Fi, the 511 API key, and the stop.
 * Saving restarts into normal mode.
 *
 * Notes:
 * - Runs only in MODE_SETUP, instead of the Wi-Fi and transit tasks.
 * - The access point has no password: anyone in range during setup can
 *   reach the form. It only exists while the device is in setup mode.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#ifndef TASK_SETUP_H
#define TASK_SETUP_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SETUP_HOST      "192.168.4.1"   /* ESP-IDF's default access point address */

void task_setup(void *arg);

/* The access point name, "munink-" plus the last 4 hex digits of its MAC.
 * Works before the task starts (the display uses it). */
void setup_ap_ssid(char *out, size_t cap);

#ifdef __cplusplus
}
#endif

#endif /* TASK_SETUP_H */
