/*
 * board.h
 *
 * munink on the Seeed XIAO ESP32C6: the pin map, and the device instances
 * built on it. The one place that knows which chip is on which pins;
 * everything else gets devices from the board_*() calls below.
 *
 * Notes:
 * - Only GPIO0-2 (D0-D2) can wake the chip from deep sleep, so the
 *   accelerometer interrupt has to live there.
 * - GPIO3/14 (RF switch) and GPIO15 (LED) are on-board; the RF switch is
 *   set up here, the LED in task_led.c.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#ifndef BOARD_H
#define BOARD_H

#include "adxl362.h"
#include "esp_err.h"
#include "hal_accel.h"
#include "hal_kvs.h"
#include "ssd1680.h"
#include "sdkconfig.h"

/* Board ID, from menuconfig (CONFIG_MUNINK_BOARD). Must match the "board"
 * key in the unit's factory data; see factory.h. */
#define BOARD_ID            CONFIG_MUNINK_BOARD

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

/* On-board RF switch (XIAO ESP32C6) */
#define PIN_RF_SW_EN        3       /* RF switch power, active low */
#define PIN_RF_SW_SEL       14      /* low = onboard ceramic antenna, high = U.FL */

/* SPI clocks, under each part's maximum */
#define EPD_SPI_HZ          (10 * 1000 * 1000)
#define ACCEL_SPI_HZ        (5 * 1000 * 1000)

/* --- Devices --- */

/* Turn on the RF switch (onboard antenna), bring up the settings store,
 * the SPI bus, the display pins, and both chips. The display is
 * only bound (no traffic until ssd1680_power_on()). A missing or
 * miswired accelerometer is logged, and board_accel() then returns NULL;
 * the board still runs without it. Call once, from app_main. */
esp_err_t board_init(void);

/* Settings store (NVS namespace "munink"). NULL if it didn't open. */
hal_kvs_s *board_kvs(void);

/* The e-paper controller. Owned by the display task. */
ssd1680_s *board_epd(void);

/* The wake accelerometer, or NULL if it didn't come up */
hal_accel_s *board_accel(void);

/* The same part, for chip-specific calls (IDs, raw registers). NULL if it
 * didn't come up. */
adxl362_s *board_adxl362(void);

#endif /* BOARD_H */
