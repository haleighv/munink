/*
 * esp32_i2c.h
 *
 * hal_i2c_s on the ESP-IDF i2c_master driver. One instance per bus; it
 * adds a device handle per address the first time that address is used.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#ifndef ESP32_I2C_H
#define ESP32_I2C_H

#include "hal_i2c.h"
#include "driver/i2c_master.h"

#ifdef __cplusplus
extern "C" {
#endif

#define ESP32_I2C_MAX_DEVS 6

typedef struct esp32_i2c_s esp32_i2c_s;

/* Bring up the bus at hz. Uses the board's external pull-ups. */
esp_err_t esp32_i2c_init(esp32_i2c_s *bus, int sda, int scl, uint32_t hz);

hal_i2c_s *esp32_i2c_hal(esp32_i2c_s *bus);

/* True if something ACKs at addr */
bool esp32_i2c_probe(esp32_i2c_s *bus, uint8_t addr);

/* ---------------------------------------------------------------------
 * Internal: allocate one, but don't touch the fields.
 * --------------------------------------------------------------------- */

struct esp32_i2c_s {
    hal_i2c_s               hal;    /* first, so a hal_i2c_s * is an esp32_i2c_s * */
    i2c_master_bus_handle_t bus;
    uint32_t                hz;
    struct {
        uint8_t                 addr;
        i2c_master_dev_handle_t dev;
    } devs[ESP32_I2C_MAX_DEVS];
};

#ifdef __cplusplus
}
#endif

#endif /* ESP32_I2C_H */
