/*
 * board.c
 *
 * Device instances for munink on the XIAO ESP32C6, see board.h. The port
 * objects (esp32_spi_s, esp32_gpio_s) live here and are handed to the
 * portable drivers as hal interfaces.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#define LOG_TAG "board"
#include "board.h"
#include "esp32_gpio.h"
#include "esp32_kvs.h"
#include "esp32_spi.h"
#include "fb.h"
#include "log.h"
#include "spi_bus.h"

#include <string.h>

_Static_assert(FB_BYTES == SSD1680_FRAME_BYTES, "fb.h layout must match the panel RAM");

/* Port objects: the bus side of each device */
static esp32_spi_s  epd_spi;
static esp32_spi_s  accel_spi;
static esp32_gpio_s epd_dc;
static esp32_gpio_s epd_rst;
static esp32_gpio_s epd_busy;

static esp32_kvs_s  kvs;
static bool         kvs_ok;

/* Drivers */
static ssd1680_s epd;
static adxl362_s accel;
static bool      accel_ok;

static esp_err_t epd_bringup(void)
{
    esp_err_t err = esp32_gpio_init_output(&epd_dc, PIN_EPD_DC, false);
    if (err == ESP_OK) {
        err = esp32_gpio_init_output(&epd_rst, PIN_EPD_RST, true);
    }
    if (err == ESP_OK) {
        err = esp32_gpio_init_input(&epd_busy, PIN_EPD_BUSY);
    }
    if (err == ESP_OK) {
        err = esp32_spi_init(&epd_spi, SPI_BUS_HOST, PIN_EPD_CS, EPD_SPI_HZ, SPI_BUS_MAX_XFER);
    }
    if (err != ESP_OK) {
        return err;
    }
    int32_t rc = ssd1680_init(&epd, esp32_spi_hal(&epd_spi), esp32_gpio_hal(&epd_dc),
                              esp32_gpio_hal(&epd_rst), esp32_gpio_hal(&epd_busy));
    return (rc == 0) ? ESP_OK : ESP_FAIL;
}

static void accel_bringup(void)
{
    esp_err_t err = esp32_spi_init(&accel_spi, SPI_BUS_HOST, PIN_ACCEL_CS, ACCEL_SPI_HZ, SPI_BUS_MAX_XFER);
    if (err != ESP_OK) {
        LOG_E("accel spi: %s", esp_err_to_name(err));
        return;
    }

    int32_t rc = adxl362_init(&accel, esp32_spi_hal(&accel_spi));
    if (rc == -ENODEV) {
        adxl362_id_s id = { 0 };
        (void)adxl362_read_id(&accel, &id);
        LOG_E("accel id mismatch: ad 0x%02x mst 0x%02x part 0x%02x (expect 0x%02x 0x%02x 0x%02x)",
              id.devid_ad, id.devid_mst, id.part_id,
              ADXL362_DEVID_AD, ADXL362_DEVID_MST, ADXL362_PART_ID);
        return;
    }
    if (rc != 0) {
        LOG_E("accel init: %s", strerror(-rc));
        return;
    }
    accel_ok = true;
    LOG_I("accel: adxl362 ok");
}

/* The XIAO's antenna switch has to be powered and pointed at the onboard
 * antenna, or Wi-Fi barely works. ESP-IDF doesn't know about it. */
static void rf_switch_init(void)
{
    gpio_config_t cfg = {
        .pin_bit_mask = (1ULL << PIN_RF_SW_EN) | (1ULL << PIN_RF_SW_SEL),
        .mode         = GPIO_MODE_OUTPUT,
    };
    ESP_ERROR_CHECK(gpio_config(&cfg));
    gpio_set_level(PIN_RF_SW_EN, 0);
    gpio_set_level(PIN_RF_SW_SEL, 0);
}

esp_err_t board_init(void)
{
    rf_switch_init();

    esp_err_t kerr = esp32_kvs_init(&kvs, "munink");
    kvs_ok = (kerr == ESP_OK);
    if (!kvs_ok) {
        LOG_E("settings store: %s", esp_err_to_name(kerr));
    }

    /* Parks the accelerometer CS high so it ignores display traffic */
    spi_bus_init();

    esp_err_t err = epd_bringup();
    if (err != ESP_OK) {
        LOG_E("display bring-up: %s", esp_err_to_name(err));
        return err;
    }
    accel_bringup();
    return ESP_OK;
}

hal_kvs_s *board_kvs(void)
{
    return kvs_ok ? esp32_kvs_hal(&kvs) : NULL;
}

ssd1680_s *board_epd(void)
{
    return &epd;
}

hal_accel_s *board_accel(void)
{
    return accel_ok ? adxl362_accel(&accel) : NULL;
}

adxl362_s *board_adxl362(void)
{
    return accel_ok ? &accel : NULL;
}
