/*
 * task_wifi.h
 *
 * Wi-Fi station task. Connects to the network in secrets.h and keeps
 * reconnecting with backoff if the link drops. Tells the LED task the
 * link state: connecting (fading white) or connected (solid white).
 *
 * Notes:
 * - Enables the XIAO's RF switch (GPIO3 low) and picks the onboard
 *   antenna (GPIO14 low) before starting the radio. ESP-IDF doesn't know
 *   about the switch, so nothing else will.
 * - The ESP-IDF event handler runs in the default event loop task. It
 *   only sets event group bits; this task does the work.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#ifndef TASK_WIFI_H
#define TASK_WIFI_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    bool     connected;     /* associated and has an IP */
    char     ssid[33];
    int8_t   rssi;          /* dBm, 0 if not connected */
    uint8_t  channel;
    uint32_t ip;            /* network byte order, 0 if none */
    uint32_t reconnects;    /* disconnects since boot */
} wifi_status_s;

void task_wifi(void *arg);

bool wifi_is_connected(void);
void wifi_get_status(wifi_status_s *out);

#ifdef __cplusplus
}
#endif

#endif /* TASK_WIFI_H */
