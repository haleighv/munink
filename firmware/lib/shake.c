/*
 * shake.c
 *
 * Shake gesture detector, see shake.h.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#include "shake.h"

#include <stddef.h>

/* Integer square root (floor) of a 32-bit value */
static uint32_t isqrt(uint32_t v)
{
    uint32_t r = 0;
    uint32_t bit = 1UL << 30;
    while (bit > v) {
        bit >>= 2;
    }
    while (bit != 0) {
        if (v >= r + bit) {
            v -= r + bit;
            r = (r >> 1) + bit;
        } else {
            r >>= 1;
        }
        bit >>= 2;
    }
    return r;
}

void shake_init(shake_s *s, uint16_t thresh_mg, uint8_t swings, uint32_t window_ms)
{
    if (s == NULL) {
        return;
    }
    if (swings < 1) {
        swings = 1;
    }
    if (swings > SHAKE_MAX_SWINGS) {
        swings = SHAKE_MAX_SWINGS;
    }
    s->thresh_mg = thresh_mg;
    s->swings    = swings;
    s->window_ms = window_ms;
    shake_reset(s);
}

void shake_reset(shake_s *s)
{
    if (s == NULL) {
        return;
    }
    s->above = false;
    s->n     = 0;
}

bool shake_feed(shake_s *s, int16_t x_mg, int16_t y_mg, int16_t z_mg, uint32_t now_ms)
{
    if (s == NULL) {
        return false;
    }
    int32_t x = x_mg, y = y_mg, z = z_mg;
    uint32_t mag = isqrt((uint32_t)(x * x + y * y + z * z));
    uint32_t dev = (mag > 1000) ? mag - 1000 : 1000 - mag;

    /* Drop swings that have aged out of the window */
    uint8_t keep = 0;
    for (uint8_t i = 0; i < s->n; i++) {
        if (now_ms - s->t[i] <= s->window_ms) {
            s->t[keep++] = s->t[i];
        }
    }
    s->n = keep;

    if (!s->above && dev > s->thresh_mg) {
        s->above = true;
        if (s->n < SHAKE_MAX_SWINGS) {
            s->t[s->n++] = now_ms;
        }
        if (s->n >= s->swings) {
            shake_reset(s);
            return true;
        }
    } else if (s->above && dev < s->thresh_mg / 2) {
        s->above = false;
    }
    return false;
}
