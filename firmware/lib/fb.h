/*
 * fb.h
 *
 * 1-bit framebuffer in the SSD1680's own RAM layout, so it can be sent to
 * the panel as-is. Portable (no HAL, no RTOS) for host unit tests.
 *
 * Layout (GDEY029T94, native portrait orientation):
 * - FB_WIDTH x FB_HEIGHT = 128 x 296 pixels
 * - row-major, FB_WIDTH / 8 = 16 bytes per row
 * - MSB of each byte is the leftmost pixel
 * - bit 1 = white, 0 = black (what the panel's B/W RAM expects)
 *
 * Coordinates are native for now: x across the short side (0-127),
 * y down the long side (0-295). Landscape rotation comes later.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#ifndef FB_H
#define FB_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define FB_WIDTH        128
#define FB_HEIGHT       296
#define FB_STRIDE       (FB_WIDTH / 8)
#define FB_BYTES        (FB_STRIDE * FB_HEIGHT)     /* 4736 */

typedef enum {
    FB_BLACK = 0,
    FB_WHITE = 1,
} fb_color_t;

typedef struct {
    uint8_t buf[FB_BYTES];
} fb_s;

void       fb_clear(fb_s *fb, fb_color_t c);
void       fb_set_pixel(fb_s *fb, int x, int y, fb_color_t c);    /* off-screen: ignored */
fb_color_t fb_get_pixel(const fb_s *fb, int x, int y);            /* off-screen: white */

/* Filled rectangle, clipped to the screen. w or h <= 0 draws nothing. */
void fb_fill_rect(fb_s *fb, int x, int y, int w, int h, fb_color_t c);

#ifdef __cplusplus
}
#endif

#endif /* FB_H */
