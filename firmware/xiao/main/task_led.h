/*
 * task_led.h
 *
 * LED task: the only code that drives the status light (the RGB
 * headlights on rev A, the XIAO's user LED on the prototype). Other tasks
 * report state and events; lib/led_pattern decides what that looks like:
 *
 *   low battery shutdown  red, 3 s
 *   error                 red blinking, 5 s
 *   button / data fetched one white blink
 *   setup mode            white breathing
 *   charging / full       amber / green (while on USB)
 *   Wi-Fi connecting      white fading
 *   Wi-Fi connected       solid white
 *
 * The prototype's LED is one color and on/off only: it's lit wherever the
 * pattern is more than half bright, so breathing and fading show as slow
 * and fast blinks, and the colors all look the same.
 *
 * The CLI can take the light over by hand (led on/off/blink/color) until
 * "led auto" hands it back.
 *
 * Notes:
 * - Everything here queues a command and never blocks; it returns false
 *   if the queue is full. Task context only.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#ifndef TASK_LED_H
#define TASK_LED_H

#include <stdbool.h>
#include <stdint.h>
#include "headlight.h"
#include "led_pattern.h"

#ifdef __cplusplus
extern "C" {
#endif

void task_led(void *arg);

/* State and events (see led_pattern.h) */
bool led_set_net(led_net_t net);
bool led_set_power(led_power_t power);
bool led_event(led_event_t ev);

/* --- By hand (CLI) --- */

typedef enum {
    LED_MODE_OFF = 0,
    LED_MODE_ON,
    LED_MODE_BLINK,         /* 50% duty, period_ms per on+off cycle */
    LED_MODE_COUNT
} led_mode_t;

#define LED_BLINK_DEFAULT_MS    500

/* Take the light over: mode in the by-hand color. period_ms 0 = default. */
bool led_set(led_mode_t mode, uint16_t period_ms);

/* By-hand color (rev A). Takes the light over too. */
bool led_set_color(headlight_rgb_s c);

/* 0 to 100 %, for everything (patterns included). Rev A only. */
bool led_set_brightness(uint8_t percent);

/* Back to the patterns */
bool led_auto(void);

bool led_has_color(void);

/* For "led status" */
typedef struct {
    bool        manual;
    led_mode_t  mode;           /* when manual */
    led_net_t   net;
    led_power_t power;
    led_event_t event;          /* showing now, or NONE */
} led_status_s;
void led_get_status(led_status_s *out);

/* "off", "on", "blink" and back, for the CLI */
const char *led_mode_name(led_mode_t mode);
bool        led_mode_from_str(const char *s, led_mode_t *out);
const char *led_net_name(led_net_t net);
const char *led_power_name(led_power_t power);

#ifdef __cplusplus
}
#endif

#endif /* TASK_LED_H */
