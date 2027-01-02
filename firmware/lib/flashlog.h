/*
 * flashlog.h
 *
 * Log records in a ring of flash sectors. Portable: talks to the flash
 * through flashlog_io_s (the device uses the "log" partition), so it's
 * host-tested against a fake NOR flash.
 *
 * Layout (scripts/logs.py decodes the same thing; keep them in step):
 *
 *   sector (4 KB):  header (16 B), then records back to back, then 0xFF
 *     header:       magic "MLOG" (u32 LE), sector sequence (u32), version
 *                   (u8), 7 bytes 0xFF
 *   record:         24 byte header, text, 0xFF padding to 16 bytes
 *     u8  magic 0xA5     u8  level ('E','W','I','D','V' or '?')
 *     u16 length         (whole record before padding)
 *     u32 sequence       (counts up forever)
 *     u16 boot           (counts up each start)
 *     u16 crc16          (CCITT-FALSE over the record with this field 0)
 *     u32 uptime_ms
 *     i64 utc_ms         (0: the clock wasn't set yet)
 *     text               (no newline, not NUL-terminated)
 *
 * The oldest sector is erased when the ring wraps. Records are 16-byte
 * aligned so the layout still works with flash encryption. A torn write
 * (power lost mid-record) fails its CRC: readers skip it, and the writer
 * starts a fresh sector rather than write after it.
 *
 * Not thread-safe: one caller at a time (the device wraps it in a lock).
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2027 haleighv
 * SPDX-License-Identifier: MIT
 */
#ifndef FLASHLOG_H
#define FLASHLOG_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define FLASHLOG_SECTOR         4096u
#define FLASHLOG_MAGIC          0x474F4C4Du     /* "MLOG" */
#define FLASHLOG_VERSION        1
#define FLASHLOG_SECTOR_HDR     16u
#define FLASHLOG_REC_MAGIC      0xA5
#define FLASHLOG_REC_HDR        24u
#define FLASHLOG_ALIGN          16u
#define FLASHLOG_TEXT_MAX       200u

/* Flash access. Offsets are from the start of the log area. Return 0 or
 * a negative errno. write only turns 1 bits into 0 (NOR). */
typedef struct {
    int32_t (*read)(void *ctx, uint32_t off, void *buf, size_t len);
    int32_t (*write)(void *ctx, uint32_t off, const void *buf, size_t len);
    int32_t (*erase_sector)(void *ctx, uint32_t off);
    void    *ctx;
    uint32_t size;          /* a multiple of FLASHLOG_SECTOR, at least 2 sectors */
} flashlog_io_s;

typedef struct {
    flashlog_io_s io;
    uint32_t sectors;
    uint32_t cur;           /* sector being written */
    uint32_t cur_seq;       /* its sector sequence */
    uint32_t woff;          /* next write offset inside it, or FLASHLOG_SECTOR: start a new one */
    uint32_t next_seq;      /* next record sequence */
    uint16_t boot;          /* this start's boot number */
} flashlog_s;

typedef struct {
    char     level;
    uint32_t seq;
    uint16_t boot;
    uint32_t uptime_ms;
    int64_t  utc_ms;
    char     text[FLASHLOG_TEXT_MAX + 1];
} flashlog_rec_s;

/* Find where the ring left off. The boot number is one past the newest
 * record's. An area with no valid sector is formatted. */
int32_t flashlog_init(flashlog_s *f, const flashlog_io_s *io);

/* Append one record for this boot (text is cut at FLASHLOG_TEXT_MAX) */
int32_t flashlog_append(flashlog_s *f, char level, uint32_t uptime_ms, int64_t utc_ms,
                        const char *text, size_t len);

/* The same, with the boot number given (records kept in RAM from before a
 * reset are written with the boot they came from) */
int32_t flashlog_append_boot(flashlog_s *f, uint16_t boot, char level, uint32_t uptime_ms,
                             int64_t utc_ms, const char *text, size_t len);

/* Walk every valid record, oldest first. cb returns false to stop.
 * Returns how many records were visited. */
typedef bool (*flashlog_cb_t)(const flashlog_rec_s *rec, void *arg);
int32_t flashlog_walk(flashlog_s *f, flashlog_cb_t cb, void *arg);

/* Erase everything and start again (the boot number carries on) */
int32_t flashlog_erase(flashlog_s *f);

typedef struct {
    uint32_t records;
    uint32_t bytes_used;        /* in sectors holding records */
    uint32_t oldest_seq, newest_seq;
    uint16_t oldest_boot, newest_boot;
} flashlog_stats_s;
int32_t flashlog_stats(flashlog_s *f, flashlog_stats_s *out);

/* Exposed for tests and the decoder */
uint16_t flashlog_crc16(const uint8_t *p, size_t len, uint16_t crc);

#ifdef __cplusplus
}
#endif

#endif /* FLASHLOG_H */
