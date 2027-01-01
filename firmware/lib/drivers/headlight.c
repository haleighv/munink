/*
 * headlight.c
 *
 * See headlight.h.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#include "headlight.h"

#include <string.h>

/* (i/16)^2.2 * 1000 for i = 0..16; interpolated in between. A table keeps
 * floating point off the MCU. */
static const uint16_t gamma_pts[17] = {
    0, 2, 10, 25, 47, 77, 116, 162, 218, 282, 356, 439, 531, 633, 745, 868, 1000,
};

uint16_t headlight_gamma_permille(uint8_t v)
{
    uint32_t pos = (uint32_t)v * 16u;           /* 0 .. 4080, in 1/255 of a table step */
    uint32_t i = pos / 255u;
    uint32_t frac = pos % 255u;
    if (i >= 16) {
        return gamma_pts[16];
    }
    return (uint16_t)(gamma_pts[i] + ((gamma_pts[i + 1] - gamma_pts[i]) * frac + 127u) / 255u);
}

static int32_t apply(headlight_s *hl)
{
    const uint8_t v[3] = { hl->color.r, hl->color.g, hl->color.b };
    for (int i = 0; i < 3; i++) {
        uint32_t duty = headlight_gamma_permille(v[i]);
        duty = duty * hl->brightness / 100u * hl->balance[i] / 100u;
        int32_t err = hal_pwm_set(hl->pwm, hl->ch[i], (uint16_t)duty);
        if (err != 0) {
            return err;
        }
    }
    return 0;
}

int32_t headlight_init(headlight_s *hl, hal_pwm_s *pwm, uint8_t r, uint8_t g, uint8_t b)
{
    if (hl == NULL || pwm == NULL) {
        return -EINVAL;
    }
    memset(hl, 0, sizeof(*hl));
    hl->pwm = pwm;
    hl->ch[0] = r;
    hl->ch[1] = g;
    hl->ch[2] = b;
    hl->brightness = 100;
    hl->balance[0] = hl->balance[1] = hl->balance[2] = 100;
    return apply(hl);
}

int32_t headlight_set_rgb(headlight_s *hl, uint8_t r, uint8_t g, uint8_t b)
{
    hl->color = (headlight_rgb_s){ r, g, b };
    return apply(hl);
}

int32_t headlight_set_color(headlight_s *hl, headlight_rgb_s c)
{
    hl->color = c;
    return apply(hl);
}

int32_t headlight_off(headlight_s *hl)
{
    return headlight_set_color(hl, HEADLIGHT_OFF);
}

int32_t headlight_set_brightness(headlight_s *hl, uint8_t percent)
{
    if (percent > 100) {
        return -EINVAL;
    }
    hl->brightness = percent;
    return apply(hl);
}

int32_t headlight_set_balance(headlight_s *hl, uint8_t red, uint8_t green, uint8_t blue)
{
    if (red > 100 || green > 100 || blue > 100) {
        return -EINVAL;
    }
    hl->balance[0] = red;
    hl->balance[1] = green;
    hl->balance[2] = blue;
    return apply(hl);
}

int32_t headlight_color_by_name(const char *name, headlight_rgb_s *out)
{
    static const struct { const char *name; headlight_rgb_s c; } names[] = {
        { "off", { 0, 0, 0 } },       { "white", { 255, 255, 255 } }, { "red", { 255, 0, 0 } },
        { "green", { 0, 255, 0 } },   { "blue", { 0, 0, 255 } },      { "amber", { 255, 110, 0 } },
        { "yellow", { 255, 200, 0 } }, { "cyan", { 0, 255, 255 } },   { "magenta", { 255, 0, 255 } },
    };
    if (name == NULL || out == NULL) {
        return -EINVAL;
    }
    for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
        if (strcmp(name, names[i].name) == 0) {
            *out = names[i].c;
            return 0;
        }
    }
    return -ENOENT;
}
