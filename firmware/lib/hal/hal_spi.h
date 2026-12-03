/*
 * hal_spi.h
 *
 * SPI device interface. One hal_spi_s per chip on the bus: the port that
 * creates it owns the chip select, clock speed, and SPI mode, so a driver
 * only ever sees bytes.
 *
 * Notes:
 * - Calls block until the transfer is done. Task context only.
 * - Thread-safe between different devices on the same bus. Not safe for
 *   one device used from two tasks at once; the owner serializes that.
 * - CS is asserted for the whole transfer, except that a port may split
 *   transfers longer than its DMA limit into chunks (CS toggles between
 *   them). Write-only streams (e-paper frames) don't care.
 * - Returns 0, or a negative errno: -EINVAL for a bad argument, -ENOSYS
 *   if the port didn't implement the call, -EIO for a bus error.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#ifndef HAL_SPI_H
#define HAL_SPI_H

#include <errno.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct hal_spi_s hal_spi_s;

/* Full duplex: clock out len bytes of tx while clocking len bytes into rx.
 * tx may be NULL (sends zeros), rx may be NULL (discards). */
static inline int32_t hal_spi_transfer(hal_spi_s *spi, const uint8_t *tx, uint8_t *rx, size_t len);

/* Write only */
static inline int32_t hal_spi_write(hal_spi_s *spi, const uint8_t *tx, size_t len);

/* ---------------------------------------------------------------------
 * Internal: filled in by the port. Callers use the functions above.
 * --------------------------------------------------------------------- */

struct hal_spi_s {
    int32_t (*transfer)(hal_spi_s *spi, const uint8_t *tx, uint8_t *rx, size_t len);
};

static inline int32_t hal_spi_transfer(hal_spi_s *spi, const uint8_t *tx, uint8_t *rx, size_t len)
{
    if (spi == NULL) {
        return -EINVAL;
    }
    if (spi->transfer == NULL) {
        return -ENOSYS;
    }
    return spi->transfer(spi, tx, rx, len);
}

static inline int32_t hal_spi_write(hal_spi_s *spi, const uint8_t *tx, size_t len)
{
    return hal_spi_transfer(spi, tx, NULL, len);
}

#ifdef __cplusplus
}
#endif

#endif /* HAL_SPI_H */
