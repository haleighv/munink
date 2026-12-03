/*
 * esp32_spi.c
 *
 * hal_spi_s on ESP-IDF spi_master, see esp32_spi.h.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#include "esp32_spi.h"

#include <string.h>
#include "driver/gpio.h"

#define POLLING_MAX     32      /* bytes; shorter transfers busy-wait instead of sleeping */

static int32_t transfer(hal_spi_s *hal, const uint8_t *tx, uint8_t *rx, size_t len)
{
    esp32_spi_s *spi = (esp32_spi_s *)hal;

    while (len > 0) {
        size_t n = (len > spi->max_xfer) ? spi->max_xfer : len;
        spi_transaction_t t = {
            .length    = n * 8,         /* bits */
            .rxlength  = (rx != NULL) ? n * 8 : 0,
            .tx_buffer = tx,
            .rx_buffer = rx,
        };
        esp_err_t err = (n <= POLLING_MAX) ? spi_device_polling_transmit(spi->dev, &t)
                                           : spi_device_transmit(spi->dev, &t);
        if (err != ESP_OK) {
            return (err == ESP_ERR_INVALID_ARG) ? -EINVAL : -EIO;
        }
        if (tx != NULL) {
            tx += n;
        }
        if (rx != NULL) {
            rx += n;
        }
        len -= n;
    }
    return 0;
}

esp_err_t esp32_spi_init(esp32_spi_s *spi, spi_host_device_t host, int cs_pin,
                         int clock_hz, size_t max_xfer)
{
    if (spi == NULL || max_xfer == 0) {
        return ESP_ERR_INVALID_ARG;
    }
    memset(spi, 0, sizeof(*spi));
    spi->hal.transfer = transfer;
    spi->max_xfer     = max_xfer;

    spi_device_interface_config_t cfg = {
        .clock_speed_hz = clock_hz,
        .mode           = 0,
        .spics_io_num   = cs_pin,
        .queue_size     = 1,
    };
    /* The board may have parked CS as a plain GPIO (held high) until now.
     * Hand it back so the SPI driver doesn't warn about taking it over;
     * reset leaves it pulled up, so CS stays high through the handoff. */
    gpio_reset_pin(cs_pin);
    return spi_bus_add_device(host, &cfg, &spi->dev);
}

hal_spi_s *esp32_spi_hal(esp32_spi_s *spi)
{
    return (spi == NULL) ? NULL : &spi->hal;
}
