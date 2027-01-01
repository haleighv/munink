/*
 * headlight.h
 *
 * The bus's RGB headlights: colors by name or RGB, overall brightness,
 * gamma so a value of 128 looks about half as bright, and per-channel
 * balance (blue and green LEDs run brighter than red at the same current).
 * Portable: drives three channels of a hal_pwm_s.
 *
 * Usage:
 *     static headlight_s hl;
 *     headlight_init(&hl, pwm, 0, 1, 2);         // red, green, blue channels
 *     headlight_set_color(&hl, HEADLIGHT_AMBER);
 *     headlight_set_brightness(&hl, 40);         // percent
 *
 * Notes:
 * - On rev A both headlights share the three lines, so this drives both.
 * - Returns 0 or a negative errno.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#ifndef HEADLIGHT_H
#define HEADLIGHT_H

#include <stdint.h>
#include "hal_pwm.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint8_t r, g, b;
} headlight_rgb_s;

/* Named colors used for status */
#define HEADLIGHT_OFF       ((headlight_rgb_s){   0,   0,   0 })
#define HEADLIGHT_WHITE     ((headlight_rgb_s){ 255, 255, 255 })
#define HEADLIGHT_RED       ((headlight_rgb_s){ 255,   0,   0 })
#define HEADLIGHT_GREEN     ((headlight_rgb_s){   0, 255,   0 })
#define HEADLIGHT_BLUE      ((headlight_rgb_s){   0,   0, 255 })
#define HEADLIGHT_AMBER     ((headlight_rgb_s){ 255, 110,   0 })
#define HEADLIGHT_YELLOW    ((headlight_rgb_s){ 255, 200,   0 })
#define HEADLIGHT_CYAN      ((headlight_rgb_s){   0, 255, 255 })
#define HEADLIGHT_MAGENTA   ((headlight_rgb_s){ 255,   0, 255 })

typedef struct headlight_s headlight_s;

int32_t headlight_init(headlight_s *hl, hal_pwm_s *pwm, uint8_t ch_red, uint8_t ch_green, uint8_t ch_blue);

int32_t headlight_set_rgb(headlight_s *hl, uint8_t r, uint8_t g, uint8_t b);
int32_t headlight_set_color(headlight_s *hl, headlight_rgb_s c);
int32_t headlight_off(headlight_s *hl);

/* 0 to 100 %, applied to every color from now on */
int32_t headlight_set_brightness(headlight_s *hl, uint8_t percent);

/* Per-channel balance, 0 to 100 % of each channel's full duty, so that
 * 255/255/255 looks white. Default 100/100/100. */
int32_t headlight_set_balance(headlight_s *hl, uint8_t red, uint8_t green, uint8_t blue);

/* Color by name ("red", "amber", ...). -ENOENT for an unknown name. */
int32_t headlight_color_by_name(const char *name, headlight_rgb_s *out);

/* Gamma 2.2 from 0-255 to permille, exposed for tests */
uint16_t headlight_gamma_permille(uint8_t v);

/* ---------------------------------------------------------------------
 * Internal: allocate one, but don't touch the fields.
 * --------------------------------------------------------------------- */

struct headlight_s {
    hal_pwm_s      *pwm;
    uint8_t         ch[3];
    uint8_t         brightness;
    uint8_t         balance[3];
    headlight_rgb_s color;
};

#ifdef __cplusplus
}
#endif

#endif /* HEADLIGHT_H */
