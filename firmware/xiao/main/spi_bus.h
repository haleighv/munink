/*
 * spi_bus.h
 *
 * The shared SPI2 bus. Brought up once in app_main(); the display and the
 * accelerometer each attach their own device (own CS, own clock speed).
 * ESP-IDF's spi_master serializes transactions between devices.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#ifndef SPI_BUS_H
#define SPI_BUS_H

#include "driver/spi_master.h"

#ifdef __cplusplus
extern "C" {
#endif

#define SPI_BUS_HOST        SPI2_HOST
#define SPI_BUS_MAX_XFER    4096    /* bytes per transaction; drivers chunk above this */

/* Init SPI2 on the board.h pins. Also parks the accelerometer CS high so
 * it ignores display traffic until its own driver attaches. */
void spi_bus_init(void);

#ifdef __cplusplus
}
#endif

#endif /* SPI_BUS_H */
