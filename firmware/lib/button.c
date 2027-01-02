/*
 * button.c
 *
 * Button gestures, see button.h.
 *
 * States:
 *   IDLE    nothing going on
 *   DOWN    WAKE1 seen, waiting to see if WAKE2 follows (click or press)
 *   HELD    WAKE2 seen, waiting to see if the long press interrupt follows
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2027 haleighv
 * SPDX-License-Identifier: MIT
 */
#include "button.h"

#include <stddef.h>
#include <strings.h>

enum { ST_IDLE = 0, ST_DOWN, ST_HELD };

static const char *const names[BUTTON_GESTURE_COUNT] = {
    "none", "down", "click", "press", "long-press", "hold-on-boot",
};

static bool in_boot_window(const button_s *b, uint32_t now_ms)
{
    return (uint32_t)(now_ms - b->boot_ms) < b->boot_window_ms;
}

static uint32_t click_after_ms(const button_s *b)
{
    return b->wake2_ms - b->wake1_ms + BUTTON_CLICK_MARGIN_MS;
}

static uint32_t long_after_ms(const button_s *b)
{
    return b->long_ms - b->wake2_ms;
}

void button_init(button_s *b, uint32_t wake1_ms, uint32_t wake2_ms, uint32_t long_ms,
                 uint32_t boot_ms, uint32_t boot_window_ms)
{
    b->wake1_ms = wake1_ms;
    b->wake2_ms = wake2_ms;
    b->long_ms = long_ms;
    b->boot_ms = boot_ms;
    b->boot_window_ms = boot_window_ms;
    b->state = ST_IDLE;
    b->from_boot = false;
    b->since_ms = 0;
    b->ended = false;
    b->ended_ms = 0;
}

static void finish(button_s *b, uint32_t now_ms)
{
    b->state = ST_IDLE;
    b->ended = true;
    b->ended_ms = now_ms;
}

static bool quiet(const button_s *b, uint32_t now_ms)
{
    return b->ended && (uint32_t)(now_ms - b->ended_ms) < BUTTON_QUIET_MS;
}

button_gesture_t button_tick(button_s *b, uint32_t now_ms)
{
    uint32_t dt = now_ms - b->since_ms;
    if (b->state == ST_DOWN && dt >= click_after_ms(b)) {
        finish(b, now_ms);
        return b->from_boot ? BUTTON_NONE : BUTTON_CLICK;
    }
    if (b->state == ST_HELD && dt > long_after_ms(b) + BUTTON_LONG_LATE_MS) {
        finish(b, now_ms);          /* let go before the long press */
    }
    return BUTTON_NONE;
}

uint32_t button_wait_ms(const button_s *b, uint32_t now_ms)
{
    uint32_t dt = now_ms - b->since_ms;
    uint32_t until;
    if (b->state == ST_DOWN) {
        until = click_after_ms(b);
    } else if (b->state == ST_HELD) {
        until = long_after_ms(b) + BUTTON_LONG_LATE_MS + 1;
    } else {
        return UINT32_MAX;
    }
    return (dt >= until) ? 0 : until - dt;
}

uint8_t button_feed(button_s *b, bool wake1, bool wake2, bool interrupt, uint32_t now_ms,
                    button_gesture_t out[BUTTON_MAX_OUT])
{
    uint8_t n = 0;

    /* Anything overdue first, so a second press doesn't swallow a click */
    button_gesture_t g = button_tick(b, now_ms);
    if (g != BUTTON_NONE) {
        out[n++] = g;
    }

    /* Repeats: flags while a press is being decided are that press's, and
     * flags just after a gesture are the charger noticing the release */
    if (b->state != ST_IDLE || quiet(b, now_ms)) {
        wake1 = false;
        if (b->state != ST_DOWN) {
            wake2 = false;      /* DOWN still wants its WAKE2 */
        }
    }

    if (wake1) {
        b->state = ST_DOWN;
        b->since_ms = now_ms;
        b->from_boot = in_boot_window(b, now_ms);
        out[n++] = BUTTON_DOWN;
    }

    if (wake2 && n < BUTTON_MAX_OUT) {
        if (!wake1 && b->state != ST_DOWN) {
            /* WAKE2 without its WAKE1 (both read late, or WAKE1 lost) */
            b->from_boot = in_boot_window(b, now_ms);
            out[n++] = BUTTON_DOWN;
        }
        if (n < BUTTON_MAX_OUT) {
            out[n++] = (b->from_boot || in_boot_window(b, now_ms)) ? BUTTON_HOLD_ON_BOOT : BUTTON_PRESS;
        }
        b->from_boot = b->from_boot || in_boot_window(b, now_ms);
        b->state = ST_HELD;
        b->since_ms = now_ms;
        return n;
    }

    if (interrupt && !wake1 && !wake2 && b->state == ST_HELD) {
        uint32_t dt = now_ms - b->since_ms;
        uint32_t want = long_after_ms(b);
        if (dt + BUTTON_LONG_EARLY_MS >= want && dt <= want + BUTTON_LONG_LATE_MS) {
            finish(b, now_ms);
            if (!b->from_boot && n < BUTTON_MAX_OUT) {
                out[n++] = BUTTON_LONG_PRESS;
            }
        }
    }
    return n;
}

/* --- GPIO button --- */

void button_pin_init(button_pin_s *b, uint32_t press_ms, uint32_t long_ms, uint32_t debounce_ms,
                     bool pressed_now, uint32_t now_ms)
{
    b->press_ms = press_ms;
    b->long_ms = long_ms;
    b->debounce_ms = debounce_ms;
    b->raw = pressed_now;
    b->raw_ms = now_ms;
    b->down = pressed_now;
    b->down_ms = now_ms;
    b->fired = 0;
    b->from_boot = pressed_now;
}

uint8_t button_pin_update(button_pin_s *b, bool pressed, uint32_t now_ms, button_gesture_t out[BUTTON_MAX_OUT])
{
    uint8_t n = 0;
    if (pressed != b->raw) {
        b->raw = pressed;
        b->raw_ms = now_ms;
    }

    /* Debounced edge */
    if (b->raw != b->down && (uint32_t)(now_ms - b->raw_ms) >= b->debounce_ms) {
        b->down = b->raw;
        if (b->down) {
            b->down_ms = b->raw_ms;
            b->fired = 0;
            b->from_boot = false;
            out[n++] = BUTTON_DOWN;
        } else {
            if (b->fired == 0 && !b->from_boot) {
                out[n++] = BUTTON_CLICK;
            }
            b->from_boot = false;
            return n;
        }
    }

    /* Held */
    if (b->down) {
        uint32_t held = now_ms - b->down_ms;
        if (b->fired == 0 && held >= b->press_ms) {
            b->fired = b->from_boot ? 2 : 1;        /* no long press after a hold on boot */
            out[n++] = b->from_boot ? BUTTON_HOLD_ON_BOOT : BUTTON_PRESS;
        }
        if (b->fired == 1 && held >= b->long_ms && n < BUTTON_MAX_OUT) {
            b->fired = 2;
            out[n++] = BUTTON_LONG_PRESS;
        }
    }
    return n;
}

uint32_t button_pin_wait_ms(const button_pin_s *b, uint32_t now_ms)
{
    uint32_t wait = UINT32_MAX;
    if (b->raw != b->down) {
        uint32_t dt = now_ms - b->raw_ms;
        wait = (dt >= b->debounce_ms) ? 0 : b->debounce_ms - dt;
    }
    if (b->down && b->fired < 2) {
        uint32_t held = now_ms - b->down_ms;
        uint32_t at = (b->fired == 0) ? b->press_ms : b->long_ms;
        uint32_t w = (held >= at) ? 0 : at - held;
        if (w < wait) {
            wait = w;
        }
    }
    return wait;
}

const char *button_gesture_name(button_gesture_t g)
{
    return (g < BUTTON_GESTURE_COUNT) ? names[g] : "?";
}

bool button_gesture_from_str(const char *s, button_gesture_t *out)
{
    for (int i = 1; i < BUTTON_GESTURE_COUNT; i++) {
        if (strcasecmp(s, names[i]) == 0) {
            *out = (button_gesture_t)i;
            return true;
        }
    }
    return false;
}
