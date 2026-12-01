/*
 * gzip.c
 *
 * Gzip unwrap + inflate. See gzip.h for the format.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#include "gzip.h"

#include "miniz.h"      /* tinfl: ROM on the device, miniz lib on the host */
#include <stddef.h>

#define GZIP_ID1        0x1f
#define GZIP_ID2        0x8b
#define GZIP_CM_DEFLATE 8
#define GZIP_HDR_LEN    10
#define GZIP_TRL_LEN    8

#define FLG_FHCRC       0x02
#define FLG_FEXTRA      0x04
#define FLG_FNAME       0x08
#define FLG_FCOMMENT    0x10

static uint32_t read_little_endian_32(const uint8_t *p)
{
    return (uint32_t)p[0] |
            ((uint32_t)p[1] << 8) |
            ((uint32_t)p[2] << 16) |
            ((uint32_t)p[3] << 24);
}

bool gzip_is_gzip(const uint8_t *src, size_t len)
{
    return ((len >= (GZIP_HDR_LEN + GZIP_TRL_LEN)) && (src[0] == GZIP_ID1) && (src[1] == GZIP_ID2));
}

size_t gzip_uncompressed_size(const uint8_t *src, size_t len)
{
    if (!gzip_is_gzip(src, len)) {
        return 0;
    }
    /* ISIZE is the last 4 bytes, little-endian */
    return (size_t)(read_little_endian_32(&src[len-4]));
}

/* Returns the offset of the deflate stream, or 0 if the header is bad */
static size_t header_len(const uint8_t *src, size_t len)
{
    size_t header_l = GZIP_HDR_LEN;
    size_t end = len - GZIP_TRL_LEN;
    /* Check that Compression Method is deflate, else bail */
    if (src[2] != GZIP_CM_DEFLATE) {
        return 0;
    }
    uint8_t flg = src[3];

    /* Variable-length extra */
    if (flg & FLG_FEXTRA) {
        if ((header_l + 2) > end) {
            return 0;
        }
        header_l += ((uint16_t)src[header_l + 1] << 8) | (uint16_t)src[header_l];
        header_l += 2;
        if (header_l > end) {
            return 0;
        }
    }

    if (flg & FLG_FNAME) {
        size_t filename_char_cnt = 0;
        for (size_t i = header_l; i < end; i++) {
            filename_char_cnt++;
            if (src[i] == 0x00) {
                break;
            }
        }
        header_l += filename_char_cnt;
    }

    if (flg & FLG_FCOMMENT) {
        size_t comment_char_cnt = 0;
        for (size_t i = header_l; i < end; i++) {
            comment_char_cnt++;
            if (src[i] == 0x00) {
                break;
            }
        }
        header_l += comment_char_cnt;
    }

    if (flg & FLG_FHCRC) {
        header_l += 2;
    }

    return (header_l < end) ? header_l : 0;
}

gzip_status_t gzip_inflate(const uint8_t *src, size_t src_len,
                           uint8_t *dst, size_t dst_cap, size_t *out_len)
{
    *out_len = 0;

    if (!gzip_is_gzip(src, src_len)) {
        return GZIP_ERR_NOT_GZIP;
    }

    size_t start = header_len(src, src_len);
    if (start == 0) {
        return GZIP_ERR_HEADER;
    }

    size_t isize = gzip_uncompressed_size(src, src_len);
    if (isize > dst_cap) {
        return GZIP_ERR_TOO_BIG;
    }

    size_t n = tinfl_decompress_mem_to_mem(dst, dst_cap, src + start,
                                           src_len - start - GZIP_TRL_LEN, 0);
    if (n == TINFL_DECOMPRESS_MEM_TO_MEM_FAILED) {
        return GZIP_ERR_INFLATE;
    }

    if (n != isize) {
        return GZIP_ERR_SIZE;
    }

    /* Check CRC */
    if ((uint32_t)mz_crc32(MZ_CRC32_INIT, dst, n) != read_little_endian_32(src + src_len - GZIP_TRL_LEN)) {
        return GZIP_ERR_CRC;
    }

    *out_len = n;
    return GZIP_OK;
}
