/*
 * adxl362.c
 *
 * ADXL362 driver, see adxl362.h. Register numbers from the ADXL362
 * datasheet (Rev. F), Table 11.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#include "esp_err.h"
#include <stdint.h>
#define LOG_TAG "accel"
#include "adxl362.h"
#include "board.h"
#include "log.h"
#include "spi_bus.h"

#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define REG_XFER_BITS       24

#define DATA_READY_TRIES    25          /* x 10 ms; covers the ~6 Hz wake-up mode */
#define ARM_SETTLE_MS       400         /* two wake-up samples: one sets the reference */

static spi_device_handle_t accel;

/* --- Registers --- */

esp_err_t adxl362_read_reg(uint8_t addr, uint8_t *val)
{
    spi_transaction_t t = {
        .flags   = SPI_TRANS_USE_TXDATA | SPI_TRANS_USE_RXDATA,
        .length  = REG_XFER_BITS,
        .tx_data = {ADXL362_CMD_READ_REG, addr, 0x00},
    };
    esp_err_t err = spi_device_polling_transmit(accel, &t);
    if (err != ESP_OK) {
        return err;
    }
    *val = t.rx_data[2];
    return ESP_OK;
}

esp_err_t adxl362_write_reg(uint8_t addr, uint8_t val)
{
    spi_transaction_t t = {
        .flags   = SPI_TRANS_USE_TXDATA,
        .length  = REG_XFER_BITS,
        .tx_data = {ADXL362_CMD_WRITE_REG, addr, val},
    };
    return spi_device_polling_transmit(accel, &t);
}

/* --- Setup --- */

static esp_err_t adxl362_attach(void)
{
    spi_device_interface_config_t cfg = {
        .clock_speed_hz = ADXL362_SCK_HZ,   /* ADXL362 SPI tops out at 8 MHz */
        .mode           = 0,
        .spics_io_num   = PIN_ACCEL_CS,
        .queue_size     = 1,
    };
    /* spi_bus_init() parked CS as a plain GPIO; hand it back so the SPI
     * driver doesn't warn about taking it over. Reset leaves it pulled up,
     * so CS stays high through the handoff. */
    gpio_reset_pin(PIN_ACCEL_CS);
    return spi_bus_add_device(SPI_BUS_HOST, &cfg, &accel);
}

esp_err_t adxl362_init(void)
{
    esp_err_t err = adxl362_attach();
    if (err != ESP_OK) {
        return err;
    }
    err = adxl362_soft_reset();
    if (err != ESP_OK) {
        return err;
    }
    vTaskDelay(pdMS_TO_TICKS(ADXL362_SOFT_RESET_MS) + 1);
    adxl362_id_s id;
    err = adxl362_read_id(&id);
    if (err != ESP_OK) {
        return err;
    }

    if ((id.devid_ad != ADXL362_DEVID_AD) ||
        (id.devid_mst != ADXL362_DEVID_MST) ||
        (id.part_id != ADXL362_PART_ID)) {
        LOG_E("adxl362 id mismatch!!");
        err = ESP_ERR_NOT_FOUND;
    }
    LOG_I("adxl362 id:");
    LOG_I("-> devid_ad: 0x%x (expect 0x%x)", id.devid_ad, ADXL362_DEVID_AD);
    LOG_I("-> devid_mst: 0x%x (expect 0x%x)", id.devid_mst, ADXL362_DEVID_MST);
    LOG_I("-> part_id: 0x%x (expect 0x%x)", id.part_id, ADXL362_PART_ID);
    LOG_I("-> rev_id: 0x%x", id.rev_id);
    if (err == ESP_OK) {
        LOG_I("accel init ok");
    }
    return err;
}

esp_err_t adxl362_read_id(adxl362_id_s *id)
{
    uint8_t reg_val;
    esp_err_t err = adxl362_read_reg(ADXL362_REG_DEVID_AD, &reg_val);
    if (err != ESP_OK) {
        return err;
    }
    id->devid_ad = reg_val;

    err = adxl362_read_reg(ADXL362_REG_DEVID_MST, &reg_val);
    if (err != ESP_OK) {
        return err;
    }
    id->devid_mst = reg_val;

    err = adxl362_read_reg(ADXL362_REG_PART_ID, &reg_val);
    if (err != ESP_OK) {
        return err;
    }
    id->part_id = reg_val;

    err = adxl362_read_reg(ADXL362_REG_REV_ID, &reg_val);
    if (err != ESP_OK) {
        return err;
    }
    id->rev_id = reg_val;

    return ESP_OK;
}

/* --- Measuring --- */

esp_err_t adxl362_start(void)
{
    uint8_t reg_val;
    esp_err_t err = adxl362_read_reg(ADXL362_REG_POWER_CTL, &reg_val);
    if (err != ESP_OK) {
        return err;
    }
    reg_val &= ~ADXL362_MEASURE_MASK;
    reg_val |= ADXL362_MEASURE_ON;
    return adxl362_write_reg(ADXL362_REG_POWER_CTL, reg_val);
}

esp_err_t adxl362_stop(void)
{
    uint8_t reg_val;
    esp_err_t err = adxl362_read_reg(ADXL362_REG_POWER_CTL, &reg_val);
    if (err != ESP_OK) {
        return err;
    }
    reg_val &= ~ADXL362_MEASURE_MASK;
    reg_val |= ADXL362_MEASURE_STANDBY; /* Zero */
    return adxl362_write_reg(ADXL362_REG_POWER_CTL, reg_val);
}

esp_err_t adxl362_read_xyz(adxl362_xyz_s *xyz)
{
    uint8_t tx[8] = {ADXL362_CMD_READ_REG, ADXL362_REG_XDATA_L};
    uint8_t rx[8] = {0};
    spi_transaction_t t = {
        .length    = sizeof(tx) * 8,
        .tx_buffer = tx,
        .rx_buffer = rx,
    };
    esp_err_t err = spi_device_polling_transmit(accel, &t);
    if (err != ESP_OK) {
        return err;
    }
    xyz->x_mg = (int16_t)((rx[3] << 8) | rx[2]);
    xyz->y_mg = (int16_t)((rx[5] << 8) | rx[4]);
    xyz->z_mg = (int16_t)((rx[7] << 8) | rx[6]);
    return ESP_OK;
}

/* --- Wake on motion --- */

esp_err_t adxl362_arm_motion_wake(uint16_t thresh_mg)
{
    if (thresh_mg > ADXL362_THRESH_MAX) {
        thresh_mg = ADXL362_THRESH_MAX;
    }

    /* Configure in standby, turn measurement on last (datasheet) */
    const struct {
        uint8_t reg;
        uint8_t val;
    } seq[] = {
        { ADXL362_REG_POWER_CTL,      ADXL362_MEASURE_STANDBY },
        { ADXL362_REG_THRESH_ACT_L,   thresh_mg & 0xFF },
        { ADXL362_REG_THRESH_ACT_H,   thresh_mg >> 8 },
        /* Referenced: compares against where the board was resting when
         * this was armed, so gravity and tilt don't count as motion.
         * TIME_ACT is skipped; wake-up mode ignores it. */
        { ADXL362_REG_ACT_INACT_CTL,  ADXL362_ACT_EN | ADXL362_ACT_REF },
        { ADXL362_REG_INTMAP1,        ADXL362_INT_ACT },      /* active high */
        { ADXL362_REG_POWER_CTL,      ADXL362_WAKEUP | ADXL362_MEASURE_ON },
    };
    for (size_t i = 0; i < sizeof(seq) / sizeof(seq[0]); i++) {
        esp_err_t err = adxl362_write_reg(seq[i].reg, seq[i].val);
        if (err != ESP_OK) {
            return err;
        }
    }

    /* Let the reference settle, then clear anything that latched while
     * the board was still being set down */
    vTaskDelay(pdMS_TO_TICKS(ARM_SETTLE_MS));
    uint8_t status;
    bool activity;
    return adxl362_read_status(&status, &activity);
}

esp_err_t adxl362_wait_data_ready(void)
{
    for (int i = 0; i < DATA_READY_TRIES; i++) {
        uint8_t status;
        esp_err_t err = adxl362_read_reg(ADXL362_REG_STATUS, &status);
        if (err != ESP_OK) {
            return err;
        }
        if (status & ADXL362_STATUS_DATA_READY) {
            return ESP_OK;
        }
        vTaskDelay(pdMS_TO_TICKS(10));
    }
    return ESP_ERR_TIMEOUT;
}

esp_err_t adxl362_read_status(uint8_t *status, bool *activity)
{
    *status = 0;
    *activity = false;
    esp_err_t err = adxl362_read_reg(ADXL362_REG_STATUS, status);
    if (err != ESP_OK) {
        return err;
    }
    *activity = (*status & ADXL362_STATUS_ACT) != 0;
    return ESP_OK;
}

esp_err_t adxl362_soft_reset(void)
{
    return adxl362_write_reg(ADXL362_REG_SOFT_RESET, ADXL362_SOFT_RESET);
}
