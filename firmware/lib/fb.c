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

void fb_init(fb_s *fb, fb_rot_t rot)
{
    fb->rot = rot;
    fb_clear(fb, FB_WHITE);
}

int fb_width(const fb_s *fb)
{
    return (fb->rot == FB_ROT_LANDSCAPE) ? FB_HEIGHT : FB_WIDTH;
}

int fb_height(const fb_s *fb)
{
    return (fb->rot == FB_ROT_LANDSCAPE) ? FB_WIDTH : FB_HEIGHT;
}

/* Logical (x, y) to native buffer coordinates. False if off-screen. */
static bool to_native(const fb_s *fb, int x, int y, int *nx, int *ny)
{
    if (x < 0 || x >= fb_width(fb) || y < 0 || y >= fb_height(fb)) {
        return false;
    }
    if (fb->rot == FB_ROT_LANDSCAPE) {
        *nx = FB_WIDTH - 1 - y;
        *ny = x;
    } else {
        *nx = x;
        *ny = y;
    }
    return true;
}

void fb_clear(fb_s *fb, fb_color_t c)
{
    memset(fb->buf, (c == FB_WHITE) ? 0xFF : 0x00, sizeof(fb->buf));
}

void fb_set_pixel(fb_s *fb, int x, int y, fb_color_t c)
{
    int nx, ny;
    if (!to_native(fb, x, y, &nx, &ny)) {
        return;
    }
    uint8_t *byte = &fb->buf[ny * FB_STRIDE + nx / 8];
    uint8_t  mask = (uint8_t)(0x80 >> (nx % 8));    /* MSB = leftmost */

    if (c == FB_WHITE) {
        *byte |= mask;
    } else {
        *byte &= (uint8_t)~mask;
    }
}

fb_color_t fb_get_pixel(const fb_s *fb, int x, int y)
{
    int nx, ny;
    if (!to_native(fb, x, y, &nx, &ny)) {
        return FB_WHITE;
    }
    uint8_t mask = (uint8_t)(0x80 >> (nx % 8));
    return (fb->buf[ny * FB_STRIDE + nx / 8] & mask) ? FB_WHITE : FB_BLACK;
}

void fb_fill_rect(fb_s *fb, int x, int y, int w, int h, fb_color_t c)
{
    /* Clip to the screen first, so the loops never test bounds */
    int x0 = (x < 0) ? 0 : x;
    int y0 = (y < 0) ? 0 : y;
    int x1 = (x + w > fb_width(fb)) ? fb_width(fb) : x + w;     /* exclusive */
    int y1 = (y + h > fb_height(fb)) ? fb_height(fb) : y + h;

    for (int py = y0; py < y1; py++) {
        for (int px = x0; px < x1; px++) {
            fb_set_pixel(fb, px, py, c);
        }
    }
}

/* --- Text --- */

static const font_glyph_s *glyph(const font_s *font, char ch)
{
    unsigned char u = (unsigned char)ch;
    if (u < font->first || u > font->last) {
        return NULL;
    }
    const font_glyph_s *g = &font->glyphs[u - font->first];
    return (g->width > 0) ? g : NULL;
}

int fb_draw_char(fb_s *fb, int x, int y, const font_s *font, char ch, fb_color_t c)
{
    const font_glyph_s *g = glyph(font, ch);
    if (g == NULL) {
        return x;
    }
    int stride = (g->width + 7) / 8;
    const uint8_t *rows = &font->bitmap[g->offset];

    for (int row = 0; row < font->height; row++) {
        for (int col = 0; col < g->width; col++) {
            if (rows[row * stride + col / 8] & (0x80 >> (col % 8))) {
                fb_set_pixel(fb, x + col, y + row, c);
            }
        }
    }
    return x + g->width;
}

int fb_draw_text(fb_s *fb, int x, int y, const font_s *font, const char *s, fb_color_t c)
{
    while (*s != '\0') {
        x = fb_draw_char(fb, x, y, font, *s++, c);
    }
    return x;
}

int fb_text_width(const font_s *font, const char *s)
{
    int w = 0;
    for (; *s != '\0'; s++) {
        const font_glyph_s *g = glyph(font, *s);
        w += (g != NULL) ? g->width : 0;
    }
    return w;
}
