/*
 * form.h
 *
 * Small helpers for the setup web page: pull fields out of an HTML form
 * POST body (application/x-www-form-urlencoded), and escape text for
 * putting back into HTML. Portable and host-tested.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#ifndef FORM_H
#define FORM_H

#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Find name in body ("a=1&b=two+words") and URL-decode its value into
 * out (cap bytes, including the NUL): '+' is a space, %XX is a byte.
 * False if the field is missing, malformed, or doesn't fit. */
bool form_get(const char *body, const char *name, char *out, size_t cap);

/* Escape &, <, >, ", ' for HTML text or a quoted attribute. False (and
 * out empty) if it doesn't fit. */
bool form_html_escape(const char *in, char *out, size_t cap);

#ifdef __cplusplus
}
#endif

#endif /* FORM_H */
