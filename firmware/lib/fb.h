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
 * Drawing coordinates depend on fb_s.rot:
 * - FB_ROT_NATIVE:    x across the short side (0-127), y down the long
 *                     side (0-295), straight onto the RAM layout above.
 * - FB_ROT_LANDSCAPE: 296 x 128 as seen with the ribbon on the right.
 *                     Logical (x, y) lands at native (127 - y, x); worked
 *                     out from the disp test photo.
 * The buffer itself is always native, so it goes to the panel unchanged.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#ifndef FB_H
#define FB_H

#include <stdbool.h>
#include <stdint.h>

#include "font.h"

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

typedef enum {
    FB_ROT_NATIVE = 0,
    FB_ROT_LANDSCAPE,
} fb_rot_t;

typedef struct {
    uint8_t  buf[FB_BYTES];
    fb_rot_t rot;           /* zero-initialized fb_s is native */
} fb_s;

/* Set the rotation and clear to white */
void fb_init(fb_s *fb, fb_rot_t rot);

/* Drawing area for the current rotation */
int  fb_width(const fb_s *fb);
int  fb_height(const fb_s *fb);

void       fb_clear(fb_s *fb, fb_color_t c);
void       fb_set_pixel(fb_s *fb, int x, int y, fb_color_t c);    /* off-screen: ignored */
fb_color_t fb_get_pixel(const fb_s *fb, int x, int y);            /* off-screen: white */

/* Filled rectangle, clipped to the screen. w or h <= 0 draws nothing. */
void fb_fill_rect(fb_s *fb, int x, int y, int w, int h, fb_color_t c);

/* Text. (x, y) is the top-left of the glyph box; the baseline is at
 * y + font->baseline. Characters the font lacks draw nothing. Returns
 * the x just past the last character. */
int fb_draw_char(fb_s *fb, int x, int y, const font_s *font, char ch, fb_color_t c);
int fb_draw_text(fb_s *fb, int x, int y, const font_s *font, const char *s, fb_color_t c);

/* Width in pixels that fb_draw_text() would use */
int fb_text_width(const font_s *font, const char *s);

#ifdef __cplusplus
}
#endif

#endif /* FB_H */
