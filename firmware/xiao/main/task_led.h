/*
 * task_led.h
 *
 * LED task: the only code that drives the user LED. Other tasks ask for a
 * mode (off, on, blink) and the LED task does the timing with a FreeRTOS
 * software timer.
 *
 * Notes:
 * - led_set() and the helpers queue a command and never block. They
 *   return false if the queue is full.
 * - Task context only.
 * - No message bus yet, so the LED task owns its own command queue. Move
 *   to a bus if more tasks start talking to each other.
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

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    LED_MODE_OFF = 0,
    LED_MODE_ON,
    LED_MODE_BLINK,         /* 50% duty, period_ms per on+off cycle */
    LED_MODE_COUNT
} led_mode_t;

#define LED_BLINK_DEFAULT_MS    500

void task_led(void *arg);

/* Ask the LED task for a mode. period_ms 0 = default for that mode. */
bool led_set(led_mode_t mode, uint16_t period_ms);

static inline bool led_on(void)                 { return led_set(LED_MODE_ON, 0); }
static inline bool led_off(void)                { return led_set(LED_MODE_OFF, 0); }
static inline bool led_blink(uint16_t ms)       { return led_set(LED_MODE_BLINK, ms); }

/* Rev A headlights: color used while on or blinking, and brightness
 * 0 to 100 %. Ignored on the prototype (led_has_color() is false). */
bool led_set_color(headlight_rgb_s c);
bool led_set_brightness(uint8_t percent);
bool led_has_color(void);

/* "off", "on", "blink" and back, for the CLI */
const char *led_mode_name(led_mode_t mode);
bool        led_mode_from_str(const char *s, led_mode_t *out);

#ifdef __cplusplus
}
#endif

#endif /* TASK_LED_H */
