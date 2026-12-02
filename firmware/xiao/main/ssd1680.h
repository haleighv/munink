/*
 * ssd1680.h
 *
 * Driver for the SSD1680 e-paper controller on the Good Display
 * GDEY029T94 (2.9", 128 x 296, black/white). Write-only SPI plus DC,
 * RST, and BUSY lines (board.h).
 *
 * Notes:
 * - spi_bus_init() must run first.
 * - Frames are fb.h layout: 4736 bytes, MSB = leftmost, 1 = white.
 * - Calls block until the panel is idle: a full refresh takes ~3 s,
 *   a partial ~0.3 s.
 *   Call from a task that can wait, never from an ISR.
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
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Attach to the SPI bus, set up the pins, hardware reset, init sequence.
 * Safe to call again: re-runs reset + init (e.g. after ssd1680_sleep()). */
esp_err_t ssd1680_init(void);

/* Load a full frame into both panel RAMs (new and previous image) */
esp_err_t ssd1680_write_frame(const uint8_t *frame);

/* Load the new frame and the one currently on the glass, for a partial
 * refresh: the panel only drives pixels that differ between the two */
esp_err_t ssd1680_write_frames(const uint8_t *frame, const uint8_t *previous);

/* Full refresh: flashes black/white a few times, ~3 s, no ghosting */
esp_err_t ssd1680_refresh_full(void);

/* Partial refresh: no flashing, ~0.3 s, ghosting builds up over many.
 * Needs ssd1680_write_frames() first. */
esp_err_t ssd1680_refresh_partial(void);

/* Deep sleep, ~1 uA. Image stays. Needs ssd1680_init() to wake. */
esp_err_t ssd1680_sleep(void);

#ifdef __cplusplus
}
#endif

#endif /* SSD1680_H */
