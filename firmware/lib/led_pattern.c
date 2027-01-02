/*
 * led_pattern.c
 *
 * Status light patterns, see led_pattern.h.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2027 haleighv
 * SPDX-License-Identifier: MIT
 */
#include "led_pattern.h"

#include <stddef.h>
#include <strings.h>

#define BLINK_TOTAL_MS  (LED_BLINK_GAP_MS + LED_BLINK_ON_MS + LED_BLINK_GAP_MS)

static const char *const event_names[LED_EVENT_COUNT] = {
    "none", "fetched", "button", "error", "low-battery",
};

static const uint32_t event_ms[LED_EVENT_COUNT] = {
    0, BLINK_TOTAL_MS, BLINK_TOTAL_MS, LED_ERROR_MS, LED_LOW_BATTERY_MS,
};

static led_rgb_s scale(led_rgb_s c, uint32_t level, uint32_t max)
{
    return (led_rgb_s){ (uint8_t)(c.r * level / max), (uint8_t)(c.g * level / max),
                        (uint8_t)(c.b * level / max) };
}

/* 0..1000 triangle over period_ms, starting dark */
static uint32_t triangle(uint32_t t, uint32_t period_ms)
{
    uint32_t ph = t % period_ms;
    uint32_t half = period_ms / 2;
    return (ph < half) ? ph * 1000u / half : (period_ms - ph) * 1000u / half;
}

/* 0..1000, a breath: eased triangle (smoothstep), dark at the start.
 * Integer only, so it's the same on the host and the C6. */
static uint32_t breath(uint32_t t, uint32_t period_ms)
{
    uint32_t x = triangle(t, period_ms);           /* 0..1000 */
    return x * x * (3000u - 2u * x) / 1000000u;    /* 3x^2 - 2x^3, scaled */
}

void led_pattern_init(led_pattern_s *p)
{
    p->net = LED_NET_NONE;
    p->power = LED_POWER_BATTERY;
    p->event = LED_EVENT_NONE;
    p->event_start_ms = 0;
}

bool led_pattern_event(led_pattern_s *p, led_event_t ev, uint32_t now_ms)
{
    if (ev <= LED_EVENT_NONE || ev >= LED_EVENT_COUNT) {
        return false;
    }
    if (p->event != LED_EVENT_NONE && (uint32_t)(now_ms - p->event_start_ms) < event_ms[p->event] &&
        ev < p->event) {
        return false;
    }
    p->event = ev;
    p->event_start_ms = now_ms;
    return true;
}

static led_rgb_s render_event(led_event_t ev, uint32_t t, uint32_t *next_ms)
{
    switch (ev) {
    case LED_EVENT_FETCHED:
    case LED_EVENT_BUTTON:
        if (t < LED_BLINK_GAP_MS) {
            *next_ms = LED_BLINK_GAP_MS - t;
            return LED_RGB_OFF;
        }
        if (t < LED_BLINK_GAP_MS + LED_BLINK_ON_MS) {
            *next_ms = LED_BLINK_GAP_MS + LED_BLINK_ON_MS - t;
            return LED_RGB_WHITE;
        }
        *next_ms = BLINK_TOTAL_MS - t;
        return LED_RGB_OFF;
    case LED_EVENT_ERROR: {
        uint32_t ph = t % LED_ERROR_PERIOD_MS;
        uint32_t half = LED_ERROR_PERIOD_MS / 2;
        *next_ms = (ph < half) ? half - ph : LED_ERROR_PERIOD_MS - ph;
        if (*next_ms > LED_ERROR_MS - t) {
            *next_ms = LED_ERROR_MS - t;
        }
        return (ph < half) ? LED_RGB_RED : LED_RGB_OFF;
    }
    case LED_EVENT_LOW_BATTERY:
        *next_ms = LED_LOW_BATTERY_MS - t;
        return LED_RGB_RED;
    default:
        *next_ms = 0;
        return LED_RGB_OFF;
    }
}

led_rgb_s led_pattern_render(led_pattern_s *p, uint32_t now_ms, uint32_t *next_ms)
{
    if (p->event != LED_EVENT_NONE) {
        uint32_t t = now_ms - p->event_start_ms;
        if (t < event_ms[p->event]) {
            return render_event(p->event, t, next_ms);
        }
        p->event = LED_EVENT_NONE;
    }

    if (p->net == LED_NET_SETUP) {
        *next_ms = LED_FRAME_MS;
        uint32_t level = breath(now_ms, LED_BREATHE_MS);
        return scale(LED_RGB_WHITE, level < 20 ? 20 : level, 1000);    /* never fully dark */
    }
    if (p->power == LED_POWER_CHARGING) {
        *next_ms = 0;
        return LED_RGB_AMBER;
    }
    if (p->power == LED_POWER_FULL) {
        *next_ms = 0;
        return LED_RGB_GREEN;
    }
    if (p->net == LED_NET_CONNECTING) {
        *next_ms = LED_FRAME_MS;
        return scale(LED_RGB_WHITE, triangle(now_ms, LED_FADE_MS), 1000);
    }
    *next_ms = 0;
    return (p->net == LED_NET_CONNECTED) ? LED_RGB_WHITE : LED_RGB_OFF;
}

const char *led_event_name(led_event_t ev)
{
    return (ev < LED_EVENT_COUNT) ? event_names[ev] : "?";
}

bool led_event_from_str(const char *s, led_event_t *out)
{
    for (int i = 1; i < LED_EVENT_COUNT; i++) {
        if (strcasecmp(s, event_names[i]) == 0) {
            *out = (led_event_t)i;
            return true;
        }
    }
    return false;
}
