/*
 * fake_i2c.h
 *
 * A fake I2C bus for driver tests: up to four parts, each a register file
 * behind a 7-bit address. Byte parts auto-increment a byte pointer (the
 * LIS2DW12, BQ25180, MAX17048's byte-addressed map). Word parts hold
 * 16-bit registers, MSB first, one per address (TMP1075).
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#ifndef FAKE_I2C_H
#define FAKE_I2C_H

#include <stdbool.h>
#include <stdint.h>
#include "hal_i2c.h"

typedef struct fake_i2c_part_s fake_i2c_part_s;

/* Called after the part's registers change from a bus write, so a test
 * can model side effects (soft reset bits that self-clear, ...) */
typedef void (*fake_i2c_on_write)(fake_i2c_part_s *part, uint8_t reg);

/* Called before a read, so a test can model read-to-clear */
typedef void (*fake_i2c_on_read)(fake_i2c_part_s *part, uint8_t reg);

struct fake_i2c_part_s {
    uint8_t  addr;
    bool     word;              /* 16-bit registers (MSB first) */
    uint8_t  regs[256];         /* byte parts */
    uint16_t words[256];        /* word parts */
    int      writes;            /* register writes seen */
    uint8_t  last_write_reg;
    fake_i2c_on_write on_write;
    fake_i2c_on_read  on_read;
};

typedef struct {
    hal_i2c_s        hal;       /* first: drivers get this pointer */
    fake_i2c_part_s *parts[4];
    int32_t          fail_with; /* nonzero: every transfer returns this */
    int              transfers;
} fake_i2c_s;

void fake_i2c_init(fake_i2c_s *bus);
void fake_i2c_add(fake_i2c_s *bus, fake_i2c_part_s *part, uint8_t addr, bool word);

#endif /* FAKE_I2C_H */
