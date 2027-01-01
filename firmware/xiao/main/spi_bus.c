/*
 * spi_bus.c
 *
 * Shared SPI2 bus, see spi_bus.h.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#define LOG_TAG "spi"
#include "spi_bus.h"
#include "board.h"
#include "log.h"

#include "driver/gpio.h"

void spi_bus_init(void)
{
    /* power_deep_sleep() holds both chip selects high through sleep.
     * A held pad ignores new settings, so release them first. */
    gpio_hold_dis(PIN_EPD_CS);
#ifdef PIN_ACCEL_CS
    gpio_hold_dis(PIN_ACCEL_CS);

    /* Accelerometer not attached yet: hold its CS high so it stays off
     * the bus and never drives MISO during display writes */
    gpio_config_t cs = {
        .pin_bit_mask = 1ULL << PIN_ACCEL_CS,
        .mode         = GPIO_MODE_OUTPUT,
    };
    ESP_ERROR_CHECK(gpio_config(&cs));
    gpio_set_level(PIN_ACCEL_CS, 1);
#endif

    spi_bus_config_t bus = {
        .sclk_io_num     = PIN_SPI_SCK,
        .mosi_io_num     = PIN_SPI_MOSI,
        .miso_io_num     = PIN_SPI_MISO,
        .quadwp_io_num   = -1,
        .quadhd_io_num   = -1,
        .max_transfer_sz = SPI_BUS_MAX_XFER,
    };
    ESP_ERROR_CHECK(spi_bus_initialize(SPI_BUS_HOST, &bus, SPI_DMA_CH_AUTO));
    LOG_I("SPI2 up: sck %d, mosi %d, miso %d", PIN_SPI_SCK, PIN_SPI_MOSI, PIN_SPI_MISO);
}
