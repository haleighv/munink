/*
 * fb.c
 *
 * 1-bit framebuffer, see fb.h for the layout.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#include "fb.h"

#include <string.h>

static bool on_screen(int x, int y)
{
    return x >= 0 && x < FB_WIDTH && y >= 0 && y < FB_HEIGHT;
}

void fb_clear(fb_s *fb, fb_color_t c)
{
    memset(fb->buf, (c == FB_WHITE) ? 0xFF : 0x00, sizeof(fb->buf));
}

void fb_set_pixel(fb_s *fb, int x, int y, fb_color_t c)
{
    if (!on_screen(x, y)) {
        return;
    }
    uint8_t *byte = &fb->buf[y * FB_STRIDE + x / 8];
    uint8_t  mask = (uint8_t)(0x80 >> (x % 8));     /* MSB = leftmost */

    if (c == FB_WHITE) {
        *byte |= mask;
    } else {
        *byte &= (uint8_t)~mask;
    }
}

fb_color_t fb_get_pixel(const fb_s *fb, int x, int y)
{
    if (!on_screen(x, y)) {
        return FB_WHITE;
    }
    uint8_t mask = (uint8_t)(0x80 >> (x % 8));
    return (fb->buf[y * FB_STRIDE + x / 8] & mask) ? FB_WHITE : FB_BLACK;
}

void fb_fill_rect(fb_s *fb, int x, int y, int w, int h, fb_color_t c)
{
    /* Clip to the screen first, so the loops never test bounds */
    int x0 = (x < 0) ? 0 : x;
    int y0 = (y < 0) ? 0 : y;
    int x1 = (x + w > FB_WIDTH) ? FB_WIDTH : x + w;     /* exclusive */
    int y1 = (y + h > FB_HEIGHT) ? FB_HEIGHT : y + h;

    for (int py = y0; py < y1; py++) {
        for (int px = x0; px < x1; px++) {
            fb_set_pixel(fb, px, py, c);
        }
    }
}
