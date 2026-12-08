/*
 * form.c
 *
 * Form decoding and HTML escaping, see form.h.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#include "form.h"

#include <string.h>

static int hex_val(char c)
{
    if (c >= '0' && c <= '9') {
        return c - '0';
    }
    if (c >= 'a' && c <= 'f') {
        return c - 'a' + 10;
    }
    if (c >= 'A' && c <= 'F') {
        return c - 'A' + 10;
    }
    return -1;
}

/* Decode the value that runs from v to the next '&' or the end */
static bool decode(const char *v, char *out, size_t cap)
{
    size_t n = 0;
    while (*v != '\0' && *v != '&') {
        char c = *v++;
        if (c == '+') {
            c = ' ';
        } else if (c == '%') {
            int hi = hex_val(v[0]);
            int lo = (hi < 0) ? -1 : hex_val(v[1]);
            if (lo < 0) {
                return false;
            }
            c = (char)(hi << 4 | lo);
            v += 2;
            if (c == '\0') {
                return false;                       /* no embedded NULs */
            }
        }
        if (n + 1 >= cap) {
            return false;
        }
        out[n++] = c;
    }
    out[n] = '\0';
    return true;
}

bool form_get(const char *body, const char *name, char *out, size_t cap)
{
    if (body == NULL || name == NULL || out == NULL || cap == 0) {
        return false;
    }
    out[0] = '\0';
    size_t name_len = strlen(name);

    const char *p = body;
    while (*p != '\0') {
        const char *end = strchr(p, '&');
        size_t pair_len = (end != NULL) ? (size_t)(end - p) : strlen(p);
        if (pair_len > name_len && strncmp(p, name, name_len) == 0 && p[name_len] == '=') {
            if (decode(p + name_len + 1, out, cap)) {
                return true;
            }
            out[0] = '\0';
            return false;
        }
        if (end == NULL) {
            break;
        }
        p = end + 1;
    }
    return false;
}

bool form_html_escape(const char *in, char *out, size_t cap)
{
    if (in == NULL || out == NULL || cap == 0) {
        return false;
    }
    size_t n = 0;
    for (; *in != '\0'; in++) {
        const char *rep = NULL;
        switch (*in) {
        case '&':  rep = "&amp;";  break;
        case '<':  rep = "&lt;";   break;
        case '>':  rep = "&gt;";   break;
        case '"':  rep = "&quot;"; break;
        case '\'': rep = "&#39;";  break;
        default:   break;
        }
        size_t len = (rep != NULL) ? strlen(rep) : 1;
        if (n + len >= cap) {
            out[0] = '\0';
            return false;
        }
        if (rep != NULL) {
            memcpy(out + n, rep, len);
        } else {
            out[n] = *in;
        }
        n += len;
    }
    out[n] = '\0';
    return true;
}
