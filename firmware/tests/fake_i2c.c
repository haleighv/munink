/*
 * fake_i2c.c
 *
 * See fake_i2c.h.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#include "fake_i2c.h"

#include <string.h>

static fake_i2c_part_s *find(fake_i2c_s *b, uint8_t addr)
{
    for (int i = 0; i < 4; i++) {
        if (b->parts[i] != NULL && b->parts[i]->addr == addr) {
            return b->parts[i];
        }
    }
    return NULL;
}

static int32_t write_read(hal_i2c_s *hal, uint8_t addr, const uint8_t *w, size_t wn, uint8_t *r, size_t rn)
{
    fake_i2c_s *b = (fake_i2c_s *)hal;
    b->transfers++;
    if (b->fail_with != 0) {
        return b->fail_with;
    }
    fake_i2c_part_s *p = find(b, addr);
    if (p == NULL || wn == 0) {
        return -EIO;                        /* NAK */
    }
    uint8_t ptr = w[0];
    if (wn > 1) {
        if (p->word) {
            if (wn != 3) {
                return -EIO;
            }
            p->words[ptr] = (uint16_t)((w[1] << 8) | w[2]);
            p->writes++;
            p->last_write_reg = ptr;
            if (p->on_write) {
                p->on_write(p, ptr);
            }
        } else {
            for (size_t i = 1; i < wn; i++) {
                uint8_t reg = (uint8_t)(ptr + i - 1);
                p->regs[reg] = w[i];
                p->writes++;
                p->last_write_reg = reg;
                if (p->on_write) {
                    p->on_write(p, reg);
                }
            }
        }
    }
    if (rn > 0) {
        if (p->on_read) {
            p->on_read(p, ptr);
        }
        if (p->word) {
            for (size_t i = 0; i < rn; i++) {
                uint16_t v = p->words[ptr];
                r[i] = (i % 2 == 0) ? (uint8_t)(v >> 8) : (uint8_t)v;
            }
        } else {
            for (size_t i = 0; i < rn; i++) {
                r[i] = p->regs[(uint8_t)(ptr + i)];
            }
        }
    }
    return 0;
}

void fake_i2c_init(fake_i2c_s *b)
{
    memset(b, 0, sizeof(*b));
    b->hal.write_read = write_read;
}

void fake_i2c_add(fake_i2c_s *b, fake_i2c_part_s *p, uint8_t addr, bool word)
{
    memset(p, 0, sizeof(*p));
    p->addr = addr;
    p->word = word;
    for (int i = 0; i < 4; i++) {
        if (b->parts[i] == NULL) {
            b->parts[i] = p;
            return;
        }
    }
}
