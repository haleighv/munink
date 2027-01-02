/*
 * flashlog.c
 *
 * Log records in a ring of flash sectors, see flashlog.h.
 *
 * Sectors are used in ring order, so walking from the sector after the
 * current one round to the current one visits them oldest first.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2027 haleighv
 * SPDX-License-Identifier: MIT
 */
#include "flashlog.h"

#include <errno.h>
#include <string.h>

#define PAD(n)  (((n) + FLASHLOG_ALIGN - 1u) & ~(FLASHLOG_ALIGN - 1u))

static uint16_t get16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static uint32_t get32(const uint8_t *p) { return (uint32_t)get16(p) | ((uint32_t)get16(p + 2) << 16); }
static void put16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void put32(uint8_t *p, uint32_t v) { put16(p, (uint16_t)v); put16(p + 2, (uint16_t)(v >> 16)); }

uint16_t flashlog_crc16(const uint8_t *p, size_t len, uint16_t crc)
{
    while (len--) {
        crc ^= (uint16_t)(*p++ << 8);
        for (int i = 0; i < 8; i++) {
            crc = (crc & 0x8000) ? (uint16_t)((crc << 1) ^ 0x1021) : (uint16_t)(crc << 1);
        }
    }
    return crc;
}

static bool all_ff(const uint8_t *p, size_t len)
{
    for (size_t i = 0; i < len; i++) {
        if (p[i] != 0xFF) {
            return false;
        }
    }
    return true;
}

/* Sector header: true and *seq if valid */
static bool sector_seq(flashlog_s *f, uint32_t s, uint32_t *seq)
{
    uint8_t h[FLASHLOG_SECTOR_HDR];
    if (f->io.read(f->io.ctx, s * FLASHLOG_SECTOR, h, sizeof(h)) != 0) {
        return false;
    }
    if (get32(h) != FLASHLOG_MAGIC || h[8] != FLASHLOG_VERSION) {
        return false;
    }
    *seq = get32(h + 4);
    return true;
}

static int32_t start_sector(flashlog_s *f, uint32_t s, uint32_t seq)
{
    int32_t rc = f->io.erase_sector(f->io.ctx, s * FLASHLOG_SECTOR);
    if (rc != 0) {
        return rc;
    }
    uint8_t h[FLASHLOG_SECTOR_HDR];
    memset(h, 0xFF, sizeof(h));
    put32(h, FLASHLOG_MAGIC);
    put32(h + 4, seq);
    h[8] = FLASHLOG_VERSION;
    rc = f->io.write(f->io.ctx, s * FLASHLOG_SECTOR, h, sizeof(h));
    if (rc != 0) {
        return rc;
    }
    f->cur = s;
    f->cur_seq = seq;
    f->woff = FLASHLOG_SECTOR_HDR;
    return 0;
}

/* Read the record at off in sector s.
 *   1  valid record in *rec, *len its padded size
 *   0  end of records (erased space)
 *  -1  bad record but its length is sane: *len is how far to skip
 *  -2  bad header: nothing more can be read from this sector */
static int read_record(flashlog_s *f, uint32_t s, uint32_t off, flashlog_rec_s *rec, uint32_t *len)
{
    uint8_t b[FLASHLOG_REC_HDR + FLASHLOG_TEXT_MAX];
    if (off + FLASHLOG_REC_HDR > FLASHLOG_SECTOR) {
        return 0;
    }
    if (f->io.read(f->io.ctx, s * FLASHLOG_SECTOR + off, b, FLASHLOG_REC_HDR) != 0) {
        return -2;
    }
    if (all_ff(b, FLASHLOG_REC_HDR)) {
        return 0;
    }
    uint16_t n = get16(b + 2);
    if (b[0] != FLASHLOG_REC_MAGIC || n < FLASHLOG_REC_HDR || n > FLASHLOG_REC_HDR + FLASHLOG_TEXT_MAX ||
        off + PAD(n) > FLASHLOG_SECTOR) {
        return -2;
    }
    *len = PAD(n);
    if (f->io.read(f->io.ctx, s * FLASHLOG_SECTOR + off + FLASHLOG_REC_HDR, b + FLASHLOG_REC_HDR,
                   n - FLASHLOG_REC_HDR) != 0) {
        return -2;
    }
    uint16_t want = get16(b + 10);
    b[10] = b[11] = 0;
    if (flashlog_crc16(b, n, 0xFFFF) != want) {
        return -1;
    }
    rec->level = (char)b[1];
    rec->seq = get32(b + 4);
    rec->boot = get16(b + 8);
    rec->uptime_ms = get32(b + 12);
    rec->utc_ms = (int64_t)((uint64_t)get32(b + 16) | ((uint64_t)get32(b + 20) << 32));
    memcpy(rec->text, b + FLASHLOG_REC_HDR, n - FLASHLOG_REC_HDR);
    rec->text[n - FLASHLOG_REC_HDR] = '\0';
    return 1;
}

/* Scan a sector's records: newest seq and boot seen, and where writing
 * can carry on (FLASHLOG_SECTOR if it can't: full, or after a bad record,
 * since the bytes after a torn write may not be erased) */
static void scan_sector(flashlog_s *f, uint32_t s, bool *any, uint32_t *max_seq, uint16_t *max_boot,
                        uint32_t *woff)
{
    uint32_t off = FLASHLOG_SECTOR_HDR;
    bool tainted = false;
    flashlog_rec_s rec;
    *woff = FLASHLOG_SECTOR;
    for (;;) {
        uint32_t len = 0;
        int r = read_record(f, s, off, &rec, &len);
        if (r == 0) {
            *woff = tainted ? FLASHLOG_SECTOR : off;
            return;
        }
        if (r == -2) {
            return;
        }
        if (r == -1) {
            tainted = true;
        } else {
            if (!*any || (int32_t)(rec.seq - *max_seq) > 0) {
                *max_seq = rec.seq;
            }
            if (!*any || (int16_t)(rec.boot - *max_boot) > 0) {
                *max_boot = rec.boot;
            }
            *any = true;
        }
        off += len;
    }
}

int32_t flashlog_init(flashlog_s *f, const flashlog_io_s *io)
{
    if (io == NULL || io->size < 2 * FLASHLOG_SECTOR || io->size % FLASHLOG_SECTOR != 0) {
        return -EINVAL;
    }
    memset(f, 0, sizeof(*f));
    f->io = *io;
    f->sectors = io->size / FLASHLOG_SECTOR;

    bool found = false;
    for (uint32_t s = 0; s < f->sectors; s++) {
        uint32_t seq;
        if (sector_seq(f, s, &seq) && (!found || (int32_t)(seq - f->cur_seq) > 0)) {
            found = true;
            f->cur = s;
            f->cur_seq = seq;
        }
    }
    if (!found) {
        f->next_seq = 1;
        f->boot = 1;
        return start_sector(f, 0, 1);
    }

    bool any = false;
    uint32_t max_seq = 0;
    uint16_t max_boot = 0;
    uint32_t prev = (f->cur + f->sectors - 1) % f->sectors;
    uint32_t pseq, woff;
    if (sector_seq(f, prev, &pseq) && pseq == f->cur_seq - 1) {
        scan_sector(f, prev, &any, &max_seq, &max_boot, &woff);
    }
    scan_sector(f, f->cur, &any, &max_seq, &max_boot, &woff);
    f->woff = woff;
    f->next_seq = any ? max_seq + 1 : 1;
    f->boot = any ? (uint16_t)(max_boot + 1) : 1;
    return 0;
}

int32_t flashlog_append_boot(flashlog_s *f, uint16_t boot, char level, uint32_t uptime_ms,
                             int64_t utc_ms, const char *text, size_t len)
{
    if (len > FLASHLOG_TEXT_MAX) {
        len = FLASHLOG_TEXT_MAX;
    }
    uint32_t n = FLASHLOG_REC_HDR + (uint32_t)len;
    uint32_t padded = PAD(n);
    if (f->woff + padded > FLASHLOG_SECTOR) {
        int32_t rc = start_sector(f, (f->cur + 1) % f->sectors, f->cur_seq + 1);
        if (rc != 0) {
            f->woff = FLASHLOG_SECTOR;
            return rc;
        }
    }

    uint8_t b[PAD(FLASHLOG_REC_HDR + FLASHLOG_TEXT_MAX)];
    memset(b, 0xFF, padded);
    b[0] = FLASHLOG_REC_MAGIC;
    b[1] = (uint8_t)level;
    put16(b + 2, (uint16_t)n);
    put32(b + 4, f->next_seq);
    put16(b + 8, boot);
    put16(b + 10, 0);
    put32(b + 12, uptime_ms);
    put32(b + 16, (uint32_t)(uint64_t)utc_ms);
    put32(b + 20, (uint32_t)((uint64_t)utc_ms >> 32));
    memcpy(b + FLASHLOG_REC_HDR, text, len);
    put16(b + 10, flashlog_crc16(b, n, 0xFFFF));

    int32_t rc = f->io.write(f->io.ctx, f->cur * FLASHLOG_SECTOR + f->woff, b, padded);
    if (rc != 0) {
        f->woff = FLASHLOG_SECTOR;      /* don't write after a failed write */
        return rc;
    }
    f->woff += padded;
    f->next_seq++;
    return 0;
}

int32_t flashlog_append(flashlog_s *f, char level, uint32_t uptime_ms, int64_t utc_ms,
                        const char *text, size_t len)
{
    return flashlog_append_boot(f, f->boot, level, uptime_ms, utc_ms, text, len);
}

int32_t flashlog_walk(flashlog_s *f, flashlog_cb_t cb, void *arg)
{
    int32_t count = 0;
    flashlog_rec_s rec;
    for (uint32_t i = 1; i <= f->sectors; i++) {
        uint32_t s = (f->cur + i) % f->sectors;
        uint32_t seq;
        if (!sector_seq(f, s, &seq) || (int32_t)(f->cur_seq - seq) < 0 ||
            f->cur_seq - seq >= f->sectors) {
            continue;       /* not part of the current ring */
        }
        uint32_t off = FLASHLOG_SECTOR_HDR;
        for (;;) {
            uint32_t len = 0;
            int r = read_record(f, s, off, &rec, &len);
            if (r == 0 || r == -2) {
                break;
            }
            if (r == 1) {
                count++;
                if (cb != NULL && !cb(&rec, arg)) {
                    return count;
                }
            }
            off += len;
        }
    }
    return count;
}

int32_t flashlog_erase(flashlog_s *f)
{
    for (uint32_t s = 0; s < f->sectors; s++) {
        int32_t rc = f->io.erase_sector(f->io.ctx, s * FLASHLOG_SECTOR);
        if (rc != 0) {
            return rc;
        }
    }
    return start_sector(f, 0, f->cur_seq + 1);
}

static bool stats_cb(const flashlog_rec_s *rec, void *arg)
{
    flashlog_stats_s *st = arg;
    if (st->records == 0) {
        st->oldest_seq = rec->seq;
        st->oldest_boot = rec->boot;
    }
    st->records++;
    st->newest_seq = rec->seq;
    st->newest_boot = rec->boot;
    return true;
}

int32_t flashlog_stats(flashlog_s *f, flashlog_stats_s *out)
{
    memset(out, 0, sizeof(*out));
    int32_t n = flashlog_walk(f, stats_cb, out);
    uint32_t used_sectors = 0;
    for (uint32_t s = 0; s < f->sectors; s++) {
        uint32_t seq;
        if (sector_seq(f, s, &seq) && f->cur_seq - seq < f->sectors) {
            used_sectors++;
        }
    }
    uint32_t in_cur = (f->woff > FLASHLOG_SECTOR) ? FLASHLOG_SECTOR : f->woff;
    out->bytes_used = (used_sectors > 0 ? used_sectors - 1 : 0) * FLASHLOG_SECTOR + in_cur;
    return n < 0 ? n : 0;
}
