/*
 * esp32_i2c.c
 *
 * See esp32_i2c.h.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#include "esp32_i2c.h"

#include <string.h>

#define XFER_TIMEOUT_MS 50

static i2c_master_dev_handle_t dev_for(esp32_i2c_s *b, uint8_t addr)
{
    for (size_t i = 0; i < ESP32_I2C_MAX_DEVS; i++) {
        if (b->devs[i].dev != NULL && b->devs[i].addr == addr) {
            return b->devs[i].dev;
        }
    }
    for (size_t i = 0; i < ESP32_I2C_MAX_DEVS; i++) {
        if (b->devs[i].dev == NULL) {
            i2c_device_config_t dc = {
                .dev_addr_length = I2C_ADDR_BIT_LEN_7,
                .device_address  = addr,
                .scl_speed_hz    = b->hz,
            };
            if (i2c_master_bus_add_device(b->bus, &dc, &b->devs[i].dev) != ESP_OK) {
                b->devs[i].dev = NULL;
                return NULL;
            }
            b->devs[i].addr = addr;
            return b->devs[i].dev;
        }
    }
    return NULL;
}

static int32_t write_read(hal_i2c_s *hal, uint8_t addr, const uint8_t *w, size_t wn, uint8_t *r, size_t rn)
{
    esp32_i2c_s *b = (esp32_i2c_s *)hal;
    i2c_master_dev_handle_t d = dev_for(b, addr);
    if (d == NULL) {
        return -ENOMEM;
    }
    esp_err_t err;
    if (rn == 0) {
        err = i2c_master_transmit(d, w, wn, XFER_TIMEOUT_MS);
    } else if (wn == 0) {
        err = i2c_master_receive(d, r, rn, XFER_TIMEOUT_MS);
    } else {
        err = i2c_master_transmit_receive(d, w, wn, r, rn, XFER_TIMEOUT_MS);
    }
    if (err == ESP_ERR_TIMEOUT) {
        return -ETIMEDOUT;
    }
    return (err == ESP_OK) ? 0 : -EIO;
}

esp_err_t esp32_i2c_init(esp32_i2c_s *b, int sda, int scl, uint32_t hz)
{
    memset(b, 0, sizeof(*b));
    b->hal.write_read = write_read;
    b->hz = hz;
    i2c_master_bus_config_t bc = {
        .i2c_port          = -1,
        .sda_io_num        = sda,
        .scl_io_num        = scl,
        .clk_source        = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = false,
    };
    return i2c_new_master_bus(&bc, &b->bus);
}

hal_i2c_s *esp32_i2c_hal(esp32_i2c_s *b)
{
    return &b->hal;
}

bool esp32_i2c_probe(esp32_i2c_s *b, uint8_t addr)
{
    return i2c_master_probe(b->bus, addr, XFER_TIMEOUT_MS) == ESP_OK;
}
