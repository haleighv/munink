/*
 * shake.h
 *
 * Shake gesture detector. Feed it accelerometer samples; it reports a
 * shake when the acceleration swings away from 1 g hard and often enough
 * in a short window. Picking the bus up or setting it down gives one or
 * two swings; a deliberate shake gives several. Portable and host-tested.
 *
 * Notes:
 * - A swing is counted when |magnitude - 1 g| rises above thresh_mg. It
 *   has to fall back under half of thresh_mg before the next one counts.
 * - shake_feed() returns true once per shake, then starts counting again.
 * - Not thread-safe: one owner.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#ifndef SHAKE_H
#define SHAKE_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SHAKE_MAX_SWINGS    8

typedef struct {
    uint16_t thresh_mg;             /* swing size, away from 1 g */
    uint8_t  swings;                /* swings needed */
    uint32_t window_ms;             /* ...within this long */
    /* state */
    bool     above;
    uint8_t  n;
    uint32_t t[SHAKE_MAX_SWINGS];   /* times of the swings in the window */
} shake_s;

/* swings is clamped to 1..SHAKE_MAX_SWINGS */
void shake_init(shake_s *s, uint16_t thresh_mg, uint8_t swings, uint32_t window_ms);

/* One sample (mg on each axis) at now_ms. True when a shake completes. */
bool shake_feed(shake_s *s, int16_t x_mg, int16_t y_mg, int16_t z_mg, uint32_t now_ms);

/* Forget any swings so far */
void shake_reset(shake_s *s);

#ifdef __cplusplus
}
#endif

#endif /* SHAKE_H */
