/*
 * board.h
 *
 * Pin map for munink on the Seeed XIAO ESP32C6. The one place to change
 * wiring. XIAO pad label in each comment.
 *
 * Notes:
 * - Only GPIO0-2 (D0-D2) can wake the chip from deep sleep, so the
 *   accelerometer interrupt has to live there.
 * - GPIO3/14 (RF switch) and GPIO15 (LED) are on-board; see task_wifi.c
 *   and task_led.c.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#ifndef BOARD_H
#define BOARD_H

/* Shared SPI bus (SPI2) */
#define PIN_SPI_SCK         19      /* D8 */
#define PIN_SPI_MOSI        18      /* D10 */
#define PIN_SPI_MISO        20      /* D9, accelerometer only */

/* E-paper (DESPI-C02 + GDEY029T94) */
#define PIN_EPD_CS          21      /* D3 */
#define PIN_EPD_DC          22      /* D4: low = command, high = data */
#define PIN_EPD_RST         16      /* D6: active low */
#define PIN_EPD_BUSY        17      /* D7: input, high while the panel is busy */

/* Accelerometer (ADXL362) */
#define PIN_ACCEL_CS        23      /* D5 */
#define PIN_ACCEL_INT1      0       /* D0, LP_GPIO0: deep sleep wake */

#endif /* BOARD_H */
