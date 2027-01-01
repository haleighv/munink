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
#include "esp32_i2c.h"
#include "fb.h"
#include "log.h"
#include "spi_bus.h"

#include <string.h>

#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

_Static_assert(FB_BYTES == SSD1680_FRAME_BYTES, "fb.h layout must match the panel RAM");

/* Port objects: the bus side of each device */
static esp32_spi_s  epd_spi;
#if !CONFIG_MUNINK_REVA
static esp32_spi_s  accel_spi;
#endif
static esp32_gpio_s epd_dc;
static esp32_gpio_s epd_rst;
static esp32_gpio_s epd_busy;

static esp32_kvs_s  kvs;
static bool         kvs_ok;

/* Drivers */
static ssd1680_s epd;
static bool      accel_ok;
#if CONFIG_MUNINK_REVA
static esp32_i2c_s i2c;
static lis2dw12_s  accel;
#else
static adxl362_s   accel;
#endif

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

#if CONFIG_MUNINK_REVA

/* --- Rev A: I2C parts --- */

#define ADDR_GAUGE      0x36
#define ADDR_CHG        0x6A

/* BQ25180 (datasheet SLUSE99C): IC_CTRL 0x07 bits 1:0 WATCHDOG_SEL, 11 =
 * off. Left on, it resets every register to default after 160 s without
 * an I2C access. ICHG_CTRL 0x04: bit 7 CHG_DIS, bits 6:0 the code;
 * 40 + (code - 31) * 10 mA above 35 mA, so 300 mA is code 57. */
#define CHG_REG_ICHG    0x04
#define CHG_REG_IC_CTRL 0x07
#define CHG_ICHG_300MA  57

static void charger_init(void)
{
    hal_i2c_s *bus = esp32_i2c_hal(&i2c);
    uint8_t v;
    if (hal_i2c_read_regs(bus, ADDR_CHG, CHG_REG_IC_CTRL, &v, 1) != 0) {
        LOG_E("charger not answering");
        return;
    }
    (void)hal_i2c_write_reg(bus, ADDR_CHG, CHG_REG_IC_CTRL, v | 0x03);
    (void)hal_i2c_write_reg(bus, ADDR_CHG, CHG_REG_ICHG, CHG_ICHG_300MA);
    LOG_I("charger: watchdog off, 300 mA");
}

static void accel_bringup(void)
{
    int32_t rc = lis2dw12_init(&accel, esp32_i2c_hal(&i2c), LIS2DW12_ADDR_SA0_HIGH);
    if (rc != 0) {
        LOG_E("accel init: %s", strerror(-rc));
        return;
    }
    accel_ok = true;
    LOG_I("accel: lis2dw12 ok");
}

int32_t board_battery_mv(void)
{
    uint8_t b[2];
    if (hal_i2c_read_regs(esp32_i2c_hal(&i2c), ADDR_GAUGE, 0x02, b, 2) != 0) {
        return -1;
    }
    uint32_t raw = ((uint32_t)b[0] << 8) | b[1];
    return (int32_t)((raw * 78125UL) / 1000000UL);      /* VCELL: 78.125 uV/LSB */
}

static bool epd_lines_driven;   /* SPI device attached to the panel lines */

/* Panel unpowered: every panel line low, so the ESP32's pins can't
 * back-power it through its protection diodes (07-epaper.md) */
static void epd_lines_low(void)
{
    static const int pins[] = { PIN_SPI_MOSI, PIN_SPI_SCK, PIN_EPD_CS, PIN_EPD_DC, PIN_EPD_RST };
    for (size_t i = 0; i < sizeof(pins) / sizeof(pins[0]); i++) {
        gpio_reset_pin(pins[i]);
        gpio_set_direction(pins[i], GPIO_MODE_OUTPUT);
        gpio_set_level(pins[i], 0);
    }
}

static esp_err_t epd_bringup(void);

bool board_epd_power(bool on)
{
    if (!on) {
        if (epd_lines_driven) {
            spi_bus_remove_device(epd_spi.dev);
            spi_bus_free(SPI_BUS_HOST);
            epd_lines_driven = false;
        }
        epd_lines_low();
        gpio_set_level(PIN_EPD_PWR, 0);
        return true;
    }
    int32_t mv = board_battery_mv();
    if (mv < BOARD_EPD_MIN_BATT_MV) {
        LOG_W("battery %ld mV: not powering the panel (needs %d)", (long)mv, BOARD_EPD_MIN_BATT_MV);
        return false;
    }
    gpio_set_level(PIN_EPD_PWR, 1);
    vTaskDelay(pdMS_TO_TICKS(20));
    if (!epd_lines_driven) {
        spi_bus_init();
        if (epd_bringup() != ESP_OK) {
            LOG_E("panel bring-up failed");
            gpio_set_level(PIN_EPD_PWR, 0);
            return false;
        }
        epd_lines_driven = true;
    }
    return true;
}

#else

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

bool board_epd_power(bool on)
{
    (void)on;
    return true;
}

int32_t board_battery_mv(void)
{
    return -1;
}

#endif

esp_err_t board_init(void)
{
    esp_err_t kerr = esp32_kvs_init(&kvs, "munink");
    kvs_ok = (kerr == ESP_OK);
    if (!kvs_ok) {
        LOG_E("settings store: %s", esp_err_to_name(kerr));
    }

#if CONFIG_MUNINK_REVA
    /* Panel off and its lines low until the display task needs it; the
     * SPI bus comes up in board_epd_power(true) */
    gpio_config_t out = { .pin_bit_mask = 1ULL << PIN_EPD_PWR, .mode = GPIO_MODE_OUTPUT };
    ESP_ERROR_CHECK(gpio_config(&out));
    gpio_set_level(PIN_EPD_PWR, 0);
    epd_lines_low();

    esp_err_t err = esp32_i2c_init(&i2c, PIN_I2C_SDA, PIN_I2C_SCL, I2C_HZ);
    if (err != ESP_OK) {
        LOG_E("i2c: %s", esp_err_to_name(err));
        return err;
    }
    charger_init();
    accel_bringup();
    LOG_I("battery %ld mV", (long)board_battery_mv());
    return ESP_OK;
#else
    rf_switch_init();

    /* Parks the accelerometer CS high so it ignores display traffic */
    spi_bus_init();

    esp_err_t err = epd_bringup();
    if (err != ESP_OK) {
        LOG_E("display bring-up: %s", esp_err_to_name(err));
        return err;
    }
    accel_bringup();
    return ESP_OK;
#endif
}

hal_kvs_s *board_kvs(void)
{
    return kvs_ok ? esp32_kvs_hal(&kvs) : NULL;
}

ssd1680_s *board_epd(void)
{
    return &epd;
}

#if CONFIG_MUNINK_REVA
hal_accel_s *board_accel(void)
{
    return accel_ok ? lis2dw12_accel(&accel) : NULL;
}

adxl362_s *board_adxl362(void)
{
    return NULL;
}

lis2dw12_s *board_lis2dw12(void)
{
    return accel_ok ? &accel : NULL;
}
#else
hal_accel_s *board_accel(void)
{
    return accel_ok ? adxl362_accel(&accel) : NULL;
}

adxl362_s *board_adxl362(void)
{
    return accel_ok ? &accel : NULL;
}

lis2dw12_s *board_lis2dw12(void)
{
    return NULL;
}
#endif
