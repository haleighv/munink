/*
 * led_pattern.h
 *
 * What the status light shows, worked out from the device's state.
 * Portable (no HAL, no RTOS): the LED task feeds it state and the time,
 * and writes out the color it returns. Host-tested.
 *
 * Three layers, the highest that has something to show wins:
 *   1. An event, shown once and then gone (highest first):
 *        low battery   solid red, 3 s
 *        error         red blinking, 5 s
 *        button        one white blink
 *        fetched       one white blink
 *      A new event replaces the one showing only if it's the same or
 *      higher.
 *   2. Setup mode: white breathing (slow).
 *   3. Power, while USB is in: charging amber, fully charged green.
 *   4. Network: connecting fading white (faster), connected solid white.
 *   Otherwise off.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2027 haleighv
 * SPDX-License-Identifier: MIT
 */
#ifndef LED_PATTERN_H
#define LED_PATTERN_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    LED_NET_NONE = 0,
    LED_NET_CONNECTING,
    LED_NET_CONNECTED,
    LED_NET_SETUP,              /* setup mode (access point up) */
} led_net_t;

typedef enum {
    LED_POWER_BATTERY = 0,      /* no USB, or USB without charging info */
    LED_POWER_CHARGING,
    LED_POWER_FULL,
} led_power_t;

/* In priority order, lowest first */
typedef enum {
    LED_EVENT_NONE = 0,
    LED_EVENT_FETCHED,
    LED_EVENT_BUTTON,
    LED_EVENT_ERROR,
    LED_EVENT_LOW_BATTERY,
    LED_EVENT_COUNT
} led_event_t;

typedef struct {
    uint8_t r, g, b;
} led_rgb_s;

#define LED_RGB_OFF     ((led_rgb_s){ 0, 0, 0 })
#define LED_RGB_WHITE   ((led_rgb_s){ 255, 255, 255 })
#define LED_RGB_RED     ((led_rgb_s){ 255, 0, 0 })
#define LED_RGB_AMBER   ((led_rgb_s){ 255, 80, 0 })
#define LED_RGB_GREEN   ((led_rgb_s){ 0, 255, 0 })

/* Timing, in ms */
#define LED_BREATHE_MS      3000    /* setup: one slow breath */
#define LED_FADE_MS         1000    /* connecting: quicker fade up and down */
#define LED_BLINK_GAP_MS    120     /* single blink: dark, white, dark */
#define LED_BLINK_ON_MS     200
#define LED_ERROR_MS        5000
#define LED_ERROR_PERIOD_MS 500     /* red for half of each */
#define LED_LOW_BATTERY_MS  3000
#define LED_FRAME_MS        25      /* redraw rate while something moves */

typedef struct {
    led_net_t   net;
    led_power_t power;
    led_event_t event;
    uint32_t    event_start_ms;
} led_pattern_s;

void led_pattern_init(led_pattern_s *p);

/* Start an event at now_ms. Ignored if a higher one is still showing.
 * Returns true if it was taken. */
bool led_pattern_event(led_pattern_s *p, led_event_t ev, uint32_t now_ms);

/* The color at now_ms. *next_ms: how long until it changes by itself
 * (LED_FRAME_MS while animating, the time left on a solid event, or 0 if
 * it won't change until the state does). Clears a finished event. */
led_rgb_s led_pattern_render(led_pattern_s *p, uint32_t now_ms, uint32_t *next_ms);

/* Names for the CLI and logs, and back */
const char *led_event_name(led_event_t ev);
bool        led_event_from_str(const char *s, led_event_t *out);

#ifdef __cplusplus
}
#endif

#endif /* LED_PATTERN_H */
