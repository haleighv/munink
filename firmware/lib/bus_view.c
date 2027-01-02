/*
 * bus_view.c
 *
 * Arrivals screen layout, see bus_view.h. All positions are in landscape
 * pixels (296 x 128), measured from the top-left.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#include "bus_view.h"

#include <stdio.h>
#include <string.h>

#define MARGIN          6
#define BADGE_PAD       8       /* left/right padding around the route number */
#define BADGE_H         54      /* same height as the big minutes digits */
#define GAP             10
#define LINE2_Y         68      /* "then ..." */

/* Minutes until arrival i, counted from now = fetch time + age */
static int minutes_until(const transit_arrivals_s *a, uint8_t i, int64_t age_s)
{
    int64_t secs = a->arrivals[i].arrive_utc - (a->now_utc + age_s);
    return (secs > 0) ? (int)(secs / 60) : 0;
}

/* Copy s into out, cut with "..." so it fits max_w pixels */
static void fit_text(const font_s *font, const char *s, int max_w, char *out, size_t cap)
{
    snprintf(out, cap, "%s", s);
    if (fb_text_width(font, out) <= max_w) {
        return;
    }
    /* Drop a character at a time and put "..." (plus the NUL) where it was */
    size_t n = strlen(out);
    while (n > 0) {
        n--;
        if (n + 4 > cap) {
            continue;
        }
        memcpy(out + n, "...", 4);
        if (fb_text_width(font, out) <= max_w) {
            return;
        }
    }
    out[0] = '\0';
}

static void centered(fb_s *fb, int y, const font_s *font, const char *s)
{
    int x = (fb_width(fb) - fb_text_width(font, s)) / 2;
    fb_draw_text(fb, (x > 0) ? x : 0, y, font, s, FB_BLACK);
}

/* True if nothing is drawn in the rectangle */
static bool is_clear(const fb_s *fb, int x, int y, int w, int h)
{
    for (int yy = y; yy < y + h; yy++) {
        for (int xx = x; xx < x + w; xx++) {
            if (fb_get_pixel(fb, xx, yy) == FB_BLACK) {
                return false;
            }
        }
    }
    return true;
}

/* Right-aligned at the top-right, row 0 or 1; skipped if the spot is taken */
static void corner_line(fb_s *fb, int row, const char *s)
{
    const int clearance = 4;
    int w = fb_text_width(&font_bold16, s);
    int x = fb_width(fb) - MARGIN - w;
    int y = 2 + row * (font_bold16.height + 1);
    if (x - clearance >= 0 && is_clear(fb, x - clearance, y, w + clearance, font_bold16.height)) {
        fb_draw_text(fb, x, y, &font_bold16, s, FB_BLACK);
    }
}

void bus_view_status(fb_s *fb, const bus_view_status_s *st)
{
    char buf[24];
    int row = 0;
    if (st->battery_pct >= 0) {
        snprintf(buf, sizeof(buf), "%d%%", st->battery_pct > 100 ? 100 : st->battery_pct);
        corner_line(fb, row++, buf);
    }
    if (st->woke != NULL && st->woke[0] != '\0') {
        snprintf(buf, sizeof(buf), "woke %s", st->woke);
        corner_line(fb, row, buf);
    }
}

void bus_view_message(fb_s *fb, const char *title, const char *detail)
{
    fb_init(fb, FB_ROT_LANDSCAPE);
    int y = (detail != NULL) ? 30 : 46;
    centered(fb, y, &font_bold30, title);
    if (detail != NULL) {
        char line[64];
        fit_text(&font_bold16, detail, fb_width(fb) - 2 * MARGIN, line, sizeof(line));
        centered(fb, y + font_bold30.height + 8, &font_bold16, line);
    }
}

void bus_view_setup(fb_s *fb, const char *ap_ssid, const char *url)
{
    fb_init(fb, FB_ROT_LANDSCAPE);
    const int max_w = fb_width(fb) - 2 * MARGIN;
    const int indent = MARGIN + 16;
    char line[64];
    char go_to[64];
    int y = 2;

    centered(fb, y, &font_bold22, "Set up munink");
    y += font_bold22.height + 2;
    fb_fill_rect(fb, MARGIN, y, max_w, 2, FB_BLACK);
    y += 6;

    fb_draw_text(fb, MARGIN, y, &font_bold16, "1. On your phone, join Wi-Fi", FB_BLACK);
    y += font_bold16.height;
    fit_text(&font_bold22, ap_ssid, max_w - 16, line, sizeof(line));
    fb_draw_text(fb, indent, y, &font_bold22, line, FB_BLACK);
    y += font_bold22.height + 2;

    fb_draw_text(fb, MARGIN, y, &font_bold16, "2. Fill in the page that opens", FB_BLACK);
    y += font_bold16.height;
    snprintf(go_to, sizeof(go_to), "or go to %s", url);
    fit_text(&font_bold16, go_to, max_w - 16, line, sizeof(line));
    fb_draw_text(fb, indent, y, &font_bold16, line, FB_BLACK);
}

void bus_view_arrivals(fb_s *fb, const transit_arrivals_s *a, int64_t age_s)
{
    if (a->count == 0) {
        bus_view_message(fb, "No buses", "none expected right now");
        return;
    }
    fb_init(fb, FB_ROT_LANDSCAPE);
    char buf[64];

    /* Route badge: white number on black */
    int badge_w = fb_text_width(&font_bold30, a->arrivals[0].line) + 2 * BADGE_PAD;
    fb_fill_rect(fb, MARGIN, MARGIN, badge_w, BADGE_H, FB_BLACK);
    fb_draw_text(fb, MARGIN + BADGE_PAD, MARGIN + (BADGE_H - font_bold30.height) / 2,
                 &font_bold30, a->arrivals[0].line, FB_WHITE);

    /* Next bus: big minutes, "min" sitting on the same baseline */
    int x = MARGIN + badge_w + GAP;
    int min0 = minutes_until(a, 0, age_s);
    if (min0 == 0) {
        fb_draw_text(fb, x, MARGIN + (BADGE_H - font_bold30.height) / 2, &font_bold30, "Due", FB_BLACK);
    } else {
        snprintf(buf, sizeof(buf), "%d", min0);
        x = fb_draw_text(fb, x, MARGIN, &font_digits72, buf, FB_BLACK);
        int baseline = MARGIN + font_digits72.baseline;
        fb_draw_text(fb, x + 4, baseline - font_bold22.baseline, &font_bold22, "min", FB_BLACK);
    }

    /* Following buses */
    if (a->count > 1) {
        int n = snprintf(buf, sizeof(buf), "then");
        for (uint8_t i = 1; i < a->count && n < (int)sizeof(buf); i++) {
            n += snprintf(buf + n, sizeof(buf) - (size_t)n, "%s %d", (i == 1) ? "" : ",",
                          minutes_until(a, i, age_s));
        }
        if (n < (int)sizeof(buf)) {
            snprintf(buf + n, sizeof(buf) - (size_t)n, " min");
        }
        fb_draw_text(fb, MARGIN, LINE2_Y, &font_bold22, buf, FB_BLACK);
    }

    /* Destination along the bottom */
    char dest[64];
    snprintf(buf, sizeof(buf), "to %s", a->arrivals[0].dest);
    fit_text(&font_bold16, buf, fb_width(fb) - 2 * MARGIN, dest, sizeof(dest));
    fb_draw_text(fb, MARGIN, fb_height(fb) - font_bold16.height - 4, &font_bold16, dest, FB_BLACK);
}
