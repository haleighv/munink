/*
 * ssd1680.h
 *
 * Driver for the SSD1680 e-paper controller, set up for the Good Display
 * GDEY029T94 (2.9", 128 x 296, black/white). Portable: it talks only
 * through a hal_spi_s (write-only), three hal_gpio_s pins, and hal_time.
 *
 * Usage:
 *     static ssd1680_s epd;
 *     ssd1680_init(&epd, spi, dc, rst, busy);   // binds, no bus traffic
 *     ssd1680_power_on(&epd);                    // reset + init sequence
 *     ssd1680_write_frame(&epd, frame);
 *     ssd1680_refresh_full(&epd);
 *     ssd1680_sleep(&epd);
 *
 * Notes:
 * - Pins: DC output (low = command), RST output (active low), BUSY input
 *   (high while the controller works).
 * - Frames are SSD1680_FRAME_BYTES, row-major in controller RAM order:
 *   SSD1680_STRIDE bytes per row, MSB = leftmost, 1 = white.
 * - Calls block until the panel is idle: a full refresh takes ~3 s, a
 *   partial ~0.3 s. Task context only, never an ISR.
 * - No globals: the caller owns the ssd1680_s.
 * - Returns 0 or a negative errno. -ETIMEDOUT means BUSY never dropped
 *   (BUSY wiring, or the FPC ribbon).
 * - Init sequence follows Good Display's sample code and GxEPD2's
 *   GDEY029T94 driver.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#ifndef SSD1680_H
#define SSD1680_H

#include <stdint.h>
#include "hal_gpio.h"
#include "hal_spi.h"

#ifdef __cplusplus
extern "C" {
#endif

/* GDEY029T94 geometry, in controller RAM order (portrait) */
#define SSD1680_WIDTH           128
#define SSD1680_HEIGHT          296
#define SSD1680_STRIDE          (SSD1680_WIDTH / 8)
#define SSD1680_FRAME_BYTES     (SSD1680_STRIDE * SSD1680_HEIGHT)   /* 4736 */

#define SSD1680_SCK_HZ_MAX      (20 * 1000000UL)    /* write clock */

typedef struct ssd1680_s ssd1680_s;

/* Bind the bus and pins. No bus traffic; call ssd1680_power_on() next. */
int32_t ssd1680_init(ssd1680_s *dev, hal_spi_s *spi, hal_gpio_s *dc,
                     hal_gpio_s *rst, hal_gpio_s *busy);

/* Hardware reset and init sequence. Also wakes it from ssd1680_sleep(). */
int32_t ssd1680_power_on(ssd1680_s *dev);

/* Load a full frame into both panel RAMs (new and previous image) */
int32_t ssd1680_write_frame(ssd1680_s *dev, const uint8_t *frame);

/* Load the new frame and the one currently on the glass, for a partial
 * refresh: the panel only drives pixels that differ between the two */
int32_t ssd1680_write_frames(ssd1680_s *dev, const uint8_t *frame, const uint8_t *previous);

/* Full refresh: flashes black/white a few times, ~3 s, no ghosting */
int32_t ssd1680_refresh_full(ssd1680_s *dev);

/* Partial refresh: no flashing, ~0.3 s, ghosting builds up over many.
 * Needs ssd1680_write_frames() first. */
int32_t ssd1680_refresh_partial(ssd1680_s *dev);

/* Deep sleep, ~1 uA. Image stays. Needs ssd1680_power_on() to wake. */
int32_t ssd1680_sleep(ssd1680_s *dev);

/* ---------------------------------------------------------------------
 * Internal: allocate one, but don't touch the fields.
 * --------------------------------------------------------------------- */

struct ssd1680_s {
    hal_spi_s  *spi;
    hal_gpio_s *dc;
    hal_gpio_s *rst;
    hal_gpio_s *busy;
};

#ifdef __cplusplus
}
#endif

#endif /* SSD1680_H */
