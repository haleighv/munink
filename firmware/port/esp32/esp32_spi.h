/*
 * esp32_spi.h
 *
 * hal_spi_s on ESP-IDF's spi_master: one esp32_spi_s per chip on an
 * already initialized bus (spi_bus_initialize()).
 *
 * Notes:
 * - Transfers longer than max_xfer are split into chunks; CS toggles
 *   between them (see hal_spi.h).
 * - spi_master is thread-safe between devices; one device is used from
 *   one task at a time.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#ifndef ESP32_SPI_H
#define ESP32_SPI_H

#include "hal_spi.h"
#include "driver/spi_master.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct esp32_spi_s esp32_spi_s;

/* Add a device to host: SPI mode 0, cs_pin, clock_hz. max_xfer must be
 * <= the bus's max_transfer_sz. */
esp_err_t esp32_spi_init(esp32_spi_s *spi, spi_host_device_t host, int cs_pin,
                         int clock_hz, size_t max_xfer);

/* The generic interface for this device */
hal_spi_s *esp32_spi_hal(esp32_spi_s *spi);

/* ---------------------------------------------------------------------
 * Internal: allocate one, but don't touch the fields.
 * --------------------------------------------------------------------- */

struct esp32_spi_s {
    hal_spi_s           hal;        /* first, so a hal_spi_s * is an esp32_spi_s * */
    spi_device_handle_t dev;
    size_t              max_xfer;
};

#ifdef __cplusplus
}
#endif

#endif /* ESP32_SPI_H */
