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
#include "ssd1680.h"
#include "hal_time.h"

#include <stdbool.h>
#include <string.h>

#define BUSY_TIMEOUT_MS     10000       /* full refresh is ~3 s */
#define BUSY_POLL_MS        10
#define RESET_PULSE_MS      10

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
#define SLEEP_MODE_1        0x01        /* deep sleep, RAM kept */

/* --- Low level --- */

static int32_t send(ssd1680_s *dev, const uint8_t *buf, size_t len, bool is_data)
{
    int32_t err = hal_gpio_set(dev->dc, is_data);
    if (err != 0) {
        return err;
    }
    return hal_spi_write(dev->spi, buf, len);
}

/* Command plus zero or more data bytes */
static int32_t cmd_data(ssd1680_s *dev, uint8_t cmd, const uint8_t *buf, size_t len)
{
    int32_t err = send(dev, &cmd, 1, false);
    if (err == 0 && len > 0) {
        err = send(dev, buf, len, true);
    }
    return err;
}

static int32_t wait_busy(ssd1680_s *dev)
{
    uint32_t start = hal_uptime_ms();
    for (;;) {
        bool busy;
        int32_t err = hal_gpio_get(dev->busy, &busy);
        if (err != 0) {
            return err;
        }
        if (!busy) {
            return 0;
        }
        if ((uint32_t)(hal_uptime_ms() - start) > BUSY_TIMEOUT_MS) {
            return -ETIMEDOUT;
        }
        hal_delay_ms(BUSY_POLL_MS);
    }
}

static int32_t hw_reset(ssd1680_s *dev)
{
    int32_t err = hal_gpio_set(dev->rst, false);
    if (err == 0) {
        hal_delay_ms(RESET_PULSE_MS);
        err = hal_gpio_set(dev->rst, true);
        hal_delay_ms(RESET_PULSE_MS);
    }
    return err;
}

static int32_t ram_cursor_home(ssd1680_s *dev)
{
    const uint8_t x = 0x00;
    const uint8_t y[] = { 0x00, 0x00 };
    int32_t err = cmd_data(dev, CMD_RAM_X_COUNTER, &x, 1);
    if (err == 0) {
        err = cmd_data(dev, CMD_RAM_Y_COUNTER, y, sizeof(y));
    }
    return err;
}

static int32_t write_ram(ssd1680_s *dev, uint8_t cmd, const uint8_t *frame)
{
    int32_t err = ram_cursor_home(dev);
    if (err == 0) {
        err = cmd_data(dev, cmd, frame, SSD1680_FRAME_BYTES);
    }
    return err;
}

static int32_t refresh(ssd1680_s *dev, uint8_t mode)
{
    if (dev == NULL) {
        return -EINVAL;
    }
    int32_t err = cmd_data(dev, CMD_UPDATE_CTRL2, &mode, 1);
    if (err == 0) {
        err = cmd_data(dev, CMD_MASTER_ACT, NULL, 0);
    }
    if (err == 0) {
        err = wait_busy(dev);
    }
    return err;
}

/* --- Setup --- */

int32_t ssd1680_init(ssd1680_s *dev, hal_spi_s *spi, hal_gpio_s *dc,
                     hal_gpio_s *rst, hal_gpio_s *busy)
{
    if (dev == NULL || spi == NULL || dc == NULL || rst == NULL || busy == NULL) {
        return -EINVAL;
    }
    memset(dev, 0, sizeof(*dev));
    dev->spi  = spi;
    dev->dc   = dc;
    dev->rst  = rst;
    dev->busy = busy;
    return hal_gpio_set(dev->rst, true);        /* out of reset until power_on */
}

int32_t ssd1680_power_on(ssd1680_s *dev)
{
    if (dev == NULL) {
        return -EINVAL;
    }

    /* 296 gate lines: MUX = 295 = 0x127, LSB first */
    const uint8_t driver_out[] = { (SSD1680_HEIGHT - 1) & 0xFF, (SSD1680_HEIGHT - 1) >> 8, 0x00 };
    /* X then Y both increment: row-major, matching the frame layout */
    const uint8_t entry = 0x03;
    /* Whole-screen RAM window. X is in bytes, Y in rows. */
    const uint8_t x_range[] = { 0x00, SSD1680_STRIDE - 1 };
    const uint8_t y_range[] = { 0x00, 0x00, (SSD1680_HEIGHT - 1) & 0xFF, (SSD1680_HEIGHT - 1) >> 8 };
    const uint8_t border = 0x05;                /* border follows LUT, white */
    const uint8_t ctrl1[] = { 0x00, 0x80 };     /* normal RAM, source output mode */
    const uint8_t temp = 0x80;                  /* internal temperature sensor */

    const struct {
        uint8_t        cmd;
        const uint8_t *data;
        size_t         len;
    } seq[] = {
        { CMD_DRIVER_OUTPUT, driver_out, sizeof(driver_out) },
        { CMD_DATA_ENTRY,    &entry,     1 },
        { CMD_RAM_X_RANGE,   x_range,    sizeof(x_range) },
        { CMD_RAM_Y_RANGE,   y_range,    sizeof(y_range) },
        { CMD_BORDER,        &border,    1 },
        { CMD_UPDATE_CTRL1,  ctrl1,      sizeof(ctrl1) },
        { CMD_TEMP_SENSOR,   &temp,      1 },
    };

    int32_t err = hw_reset(dev);
    if (err == 0) {
        err = wait_busy(dev);
    }
    if (err == 0) {
        err = cmd_data(dev, CMD_SW_RESET, NULL, 0);
    }
    if (err == 0) {
        err = wait_busy(dev);
    }
    for (size_t i = 0; err == 0 && i < sizeof(seq) / sizeof(seq[0]); i++) {
        err = cmd_data(dev, seq[i].cmd, seq[i].data, seq[i].len);
    }
    if (err == 0) {
        err = wait_busy(dev);
    }
    return err;
}

/* --- Drawing --- */

int32_t ssd1680_write_frame(ssd1680_s *dev, const uint8_t *frame)
{
    /* Both RAMs get the frame, so a later partial refresh starts from a
     * known "previous" image */
    return ssd1680_write_frames(dev, frame, frame);
}

int32_t ssd1680_write_frames(ssd1680_s *dev, const uint8_t *frame, const uint8_t *previous)
{
    if (dev == NULL || frame == NULL || previous == NULL) {
        return -EINVAL;
    }
    int32_t err = write_ram(dev, CMD_WRITE_RAM_BW, frame);
    if (err == 0) {
        err = write_ram(dev, CMD_WRITE_RAM_RED, previous);
    }
    return err;
}

int32_t ssd1680_refresh_full(ssd1680_s *dev)
{
    return refresh(dev, UPDATE_FULL);
}

int32_t ssd1680_refresh_partial(ssd1680_s *dev)
{
    return refresh(dev, UPDATE_PARTIAL);
}

int32_t ssd1680_sleep(ssd1680_s *dev)
{
    if (dev == NULL) {
        return -EINVAL;
    }
    const uint8_t mode = SLEEP_MODE_1;
    return cmd_data(dev, CMD_DEEP_SLEEP, &mode, 1);
}
