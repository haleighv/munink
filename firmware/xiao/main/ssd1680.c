/*
 * ssd1680.c
 *
 * SSD1680 / GDEY029T94 driver, see ssd1680.h.
 *
 * Protocol: every byte is either a command (DC low) or data (DC high).
 * A command is one byte, followed by zero or more data bytes. BUSY goes
 * high while the controller is working (reset, refresh) and low when it
 * can take the next command.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#define LOG_TAG "epd"
#include "ssd1680.h"
#include "board.h"
#include "fb.h"
#include "log.h"
#include "spi_bus.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/gpio.h"
#include "driver/spi_master.h"

#define EPD_SPI_HZ          (10 * 1000 * 1000)  /* SSD1680 writes up to 20 MHz */
#define BUSY_TIMEOUT_MS     10000               /* full refresh is ~3 s */

/* SSD1680 commands used here (datasheet section 6) */
#define CMD_DRIVER_OUTPUT   0x01
#define CMD_DEEP_SLEEP      0x10
#define CMD_DATA_ENTRY      0x11
#define CMD_SW_RESET        0x12
#define CMD_TEMP_SENSOR     0x18
#define CMD_MASTER_ACT      0x20
#define CMD_UPDATE_CTRL1    0x21
#define CMD_UPDATE_CTRL2    0x22
#define CMD_WRITE_RAM_BW    0x24        /* new image */
#define CMD_WRITE_RAM_RED   0x26        /* previous image (partial refresh base) */
#define CMD_BORDER          0x3C
#define CMD_RAM_X_RANGE     0x44
#define CMD_RAM_Y_RANGE     0x45
#define CMD_RAM_X_COUNTER   0x4E
#define CMD_RAM_Y_COUNTER   0x4F

#define UPDATE_FULL         0xF7        /* clock + analog on, load temp + LUT, display, off */
#define UPDATE_PARTIAL      0xFC        /* same, but display mode 2 (partial LUT) */

static spi_device_handle_t dev;

/* --- Low level --- */

static esp_err_t send(const uint8_t *buf, size_t len, int dc)
{
    gpio_set_level(PIN_EPD_DC, dc);

    while (len > 0) {
        size_t n = (len > SPI_BUS_MAX_XFER) ? SPI_BUS_MAX_XFER : len;
        spi_transaction_t t = {
            .length    = n * 8,         /* bits */
            .tx_buffer = buf,
        };
        esp_err_t err = spi_device_transmit(dev, &t);
        if (err != ESP_OK) {
            return err;
        }
        buf += n;
        len -= n;
    }
    return ESP_OK;
}

static esp_err_t cmd(uint8_t c)
{
    return send(&c, 1, 0);
}

static esp_err_t data(const uint8_t *buf, size_t len)
{
    return send(buf, len, 1);
}

/* Command plus a few data bytes, the common case */
static esp_err_t cmd_data(uint8_t c, const uint8_t *buf, size_t len)
{
    esp_err_t err = cmd(c);
    if (err == ESP_OK && len > 0) {
        err = data(buf, len);
    }
    return err;
}

static esp_err_t wait_busy(void)
{
    TickType_t start = xTaskGetTickCount();
    while (gpio_get_level(PIN_EPD_BUSY) == 1) {
        if ((xTaskGetTickCount() - start) > pdMS_TO_TICKS(BUSY_TIMEOUT_MS)) {
            LOG_E("busy timeout: check BUSY wiring (D7) and the FPC ribbon");
            return ESP_ERR_TIMEOUT;
        }
        vTaskDelay(pdMS_TO_TICKS(10));
    }
    LOG_D("busy for %lu ms",
          (unsigned long)((xTaskGetTickCount() - start) * portTICK_PERIOD_MS));
    return ESP_OK;
}

static void hw_reset(void)
{
    gpio_set_level(PIN_EPD_RST, 0);
    vTaskDelay(pdMS_TO_TICKS(10));
    gpio_set_level(PIN_EPD_RST, 1);
    vTaskDelay(pdMS_TO_TICKS(10));
}

/* --- Setup --- */

static esp_err_t attach(void)
{
    if (dev != NULL) {
        return ESP_OK;
    }

    gpio_config_t out = {
        .pin_bit_mask = (1ULL << PIN_EPD_DC) | (1ULL << PIN_EPD_RST),
        .mode         = GPIO_MODE_OUTPUT,
    };
    ESP_ERROR_CHECK(gpio_config(&out));
    gpio_set_level(PIN_EPD_RST, 1);

    gpio_config_t in = {
        .pin_bit_mask = 1ULL << PIN_EPD_BUSY,
        .mode         = GPIO_MODE_INPUT,
    };
    ESP_ERROR_CHECK(gpio_config(&in));

    spi_device_interface_config_t cfg = {
        .clock_speed_hz = EPD_SPI_HZ,
        .mode           = 0,
        .spics_io_num   = PIN_EPD_CS,
        .queue_size     = 1,
    };
    return spi_bus_add_device(SPI_BUS_HOST, &cfg, &dev);
}

esp_err_t ssd1680_init(void)
{
    esp_err_t err = attach();
    if (err != ESP_OK) {
        return err;
    }

    hw_reset();
    if ((err = wait_busy()) != ESP_OK) {
        return err;
    }
    cmd(CMD_SW_RESET);
    if ((err = wait_busy()) != ESP_OK) {
        return err;
    }

    /* 296 gate lines: MUX = 295 = 0x127, LSB first */
    const uint8_t driver_out[] = { (FB_HEIGHT - 1) & 0xFF, (FB_HEIGHT - 1) >> 8, 0x00 };
    cmd_data(CMD_DRIVER_OUTPUT, driver_out, sizeof(driver_out));

    /* X then Y both increment: matches the fb.h row-major layout */
    const uint8_t entry = 0x03;
    cmd_data(CMD_DATA_ENTRY, &entry, 1);

    /* Whole-screen RAM window. X is in bytes, Y in rows. */
    const uint8_t x_range[] = { 0x00, FB_STRIDE - 1 };
    const uint8_t y_range[] = { 0x00, 0x00, (FB_HEIGHT - 1) & 0xFF, (FB_HEIGHT - 1) >> 8 };
    cmd_data(CMD_RAM_X_RANGE, x_range, sizeof(x_range));
    cmd_data(CMD_RAM_Y_RANGE, y_range, sizeof(y_range));

    const uint8_t border = 0x05;                     /* border follows LUT, white */
    cmd_data(CMD_BORDER, &border, 1);

    const uint8_t ctrl1[] = { 0x00, 0x80 };         /* normal RAM, source output mode */
    cmd_data(CMD_UPDATE_CTRL1, ctrl1, sizeof(ctrl1));

    const uint8_t temp = 0x80;                       /* internal temperature sensor */
    cmd_data(CMD_TEMP_SENSOR, &temp, 1);

    err = wait_busy();
    if (err == ESP_OK) {
        LOG_I("panel init ok");
    }
    return err;
}

/* --- Drawing --- */

static void ram_cursor_home(void)
{
    const uint8_t x = 0x00;
    const uint8_t y[] = { 0x00, 0x00 };
    cmd_data(CMD_RAM_X_COUNTER, &x, 1);
    cmd_data(CMD_RAM_Y_COUNTER, y, sizeof(y));
}

esp_err_t ssd1680_write_frame(const uint8_t *frame)
{
    if (dev == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    /* Both RAMs get the frame, so a later partial refresh starts from
     * a known "previous" image */
    ram_cursor_home();
    esp_err_t err = cmd_data(CMD_WRITE_RAM_BW, frame, FB_BYTES);
    if (err == ESP_OK) {
        ram_cursor_home();
        err = cmd_data(CMD_WRITE_RAM_RED, frame, FB_BYTES);
    }
    return err;
}

esp_err_t ssd1680_write_frames(const uint8_t *frame, const uint8_t *previous)
{
    if (dev == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    ram_cursor_home();
    esp_err_t err = cmd_data(CMD_WRITE_RAM_BW, frame, FB_BYTES);
    if (err == ESP_OK) {
        ram_cursor_home();
        err = cmd_data(CMD_WRITE_RAM_RED, previous, FB_BYTES);
    }
    return err;
}

static esp_err_t refresh(uint8_t mode)
{
    if (dev == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    cmd_data(CMD_UPDATE_CTRL2, &mode, 1);
    cmd(CMD_MASTER_ACT);
    return wait_busy();
}

esp_err_t ssd1680_refresh_full(void)
{
    return refresh(UPDATE_FULL);
}

esp_err_t ssd1680_refresh_partial(void)
{
    return refresh(UPDATE_PARTIAL);
}

esp_err_t ssd1680_sleep(void)
{
    if (dev == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    const uint8_t mode = 0x01;                       /* deep sleep mode 1, RAM kept */
    return cmd_data(CMD_DEEP_SLEEP, &mode, 1);
}
