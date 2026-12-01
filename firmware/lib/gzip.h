/*
 * gzip.h
 *
 * Unwrap a gzip buffer and inflate it in one shot with miniz's tinfl.
 * Portable (no HAL, no RTOS): on the device tinfl comes from the ESP32-C6
 * ROM (esp_rom's miniz.h), on the host from the miniz library.
 *
 * Gzip layout (RFC 1952):
 * - 10-byte header: 1f 8b 08 FLG MTIME(4) XFL OS
 * - optional fields, in this order, if FLG says so:
 *     FEXTRA  (bit 2): 2-byte little-endian length, then that many bytes
 *     FNAME   (bit 3): zero-terminated string
 *     FCOMMENT(bit 4): zero-terminated string
 *     FHCRC   (bit 1): 2 bytes
 * - raw deflate stream
 * - 8-byte trailer: CRC32, ISIZE (uncompressed length mod 2^32), both LE
 *
 * Notes:
 * - Whole buffer in, whole buffer out. No streaming.
 * - tinfl_decompress_mem_to_mem() puts an ~11 KB decompressor on the
 *   stack. Call from a task with room for it.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#ifndef GZIP_H
#define GZIP_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    GZIP_OK            =  0,
    GZIP_ERR_NOT_GZIP  = -1,    /* no 1f 8b magic, or too short */
    GZIP_ERR_HEADER    = -2,    /* bad method or optional fields run off the end */
    GZIP_ERR_TOO_BIG   = -3,    /* ISIZE doesn't fit in dst */
    GZIP_ERR_INFLATE   = -4,    /* tinfl failed */
    GZIP_ERR_SIZE      = -5,    /* inflated length != ISIZE */
    GZIP_ERR_CRC       = -6     /* CRC32 mismatch */
} gzip_status_t;

/* True if buf starts with the gzip magic (1f 8b) */
bool gzip_is_gzip(const uint8_t *src, size_t len);

/* ISIZE from the trailer: how big dst needs to be. 0 if not gzip. */
size_t gzip_uncompressed_size(const uint8_t *src, size_t len);

/* Inflate src into dst (dst_cap bytes). Writes the length to *out_len.
 * Doesn't NUL-terminate; leave a byte spare if you need a string. */
gzip_status_t gzip_inflate(const uint8_t *src, size_t src_len,
                           uint8_t *dst, size_t dst_cap, size_t *out_len);

#ifdef __cplusplus
}
#endif

#endif /* GZIP_H */
