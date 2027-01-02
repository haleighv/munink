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
#include "esp32_pwm.h"
#include "charge.h"
#include "fb.h"
#include "log.h"
#include "spi_bus.h"

#include <errno.h>
#include <string.h>

#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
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
static esp32_pwm_s pwm;
static bq25180_s   charger;
static max17048_s  gauge;
static tmp1075_s   temperature;
static headlight_s headlight;
static bool        charger_ok, gauge_ok, temperature_ok, headlight_ok;
static SemaphoreHandle_t charger_lock;
static board_button_hook_t button_hook;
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

static void charger_bringup(void)
{
    charger_lock = xSemaphoreCreateMutex();
    configASSERT(charger_lock != NULL);
    int32_t rc = bq25180_init(&charger, esp32_i2c_hal(&i2c));
    if (rc != 0) {
        LOG_E("charger init: %s", strerror(-rc));
        return;
    }
    /* Left on, the watchdog resets every register to default after 160 s
     * without an I2C access, dropping the charge current back to 10 mA.
     * Current and voltage are charge.c's job (temperature limits). */
    rc = bq25180_set_watchdog(&charger, BQ25180_WATCHDOG_OFF);
    if (rc == 0) {
        /* Charge state changes too, so the light follows plug in, charging
         * and done without waiting for charge.c's next pass */
        rc = bq25180_set_interrupts(&charger, BQ25180_INT_DEFAULT | BQ25180_INT_CHARGE_STATUS);
    }
    if (rc == 0) {
        /* Button timing for the gestures (task_button.c). The long press
         * only interrupts: the firmware decides what it does (turn off),
         * so the charger's own action is none. */
        rc = bq25180_set_button(&charger, true, BOARD_BUTTON_WAKE1_MS, BOARD_BUTTON_WAKE2_MS,
                                BOARD_BUTTON_LONG_S, BQ25180_LONG_PRESS_NONE, false);
    }
    if (rc != 0) {
        LOG_E("charger setup: %s", strerror(-rc));
        return;
    }
    charger_ok = true;
    LOG_I("charger: watchdog off, button %u/%u ms, long press %u s",
          BOARD_BUTTON_WAKE1_MS, BOARD_BUTTON_WAKE2_MS, BOARD_BUTTON_LONG_S);
}

static void temperature_bringup(void)
{
    int32_t rc = tmp1075_init(&temperature, esp32_i2c_hal(&i2c), TMP1075_ADDR_GND);
    if (rc == 0) {
        rc = tmp1075_set_continuous(&temperature, TMP1075_RATE_220MS);
    }
    if (rc != 0) {
        LOG_E("temperature sensor init: %s", strerror(-rc));
        return;
    }
    temperature_ok = true;
}

static void gauge_bringup(void)
{
    int32_t rc = max17048_init(&gauge, esp32_i2c_hal(&i2c));
    if (rc != 0) {
        LOG_E("fuel gauge init: %s", strerror(-rc));
        return;
    }
    gauge_ok = true;
    /* The gauge's model drifts with temperature; the board sensor is
     * close enough to the cell. Datasheet default RCOMP tempcos. */
    int32_t mc;
    if (temperature_ok && tmp1075_read_mc(&temperature, &mc) == 0) {
        (void)max17048_compensate_temperature(&gauge, mc, MAX17048_RCOMP0_DEFAULT,
                                              MAX17048_TEMPCO_UP_X100, MAX17048_TEMPCO_DOWN_X100);
    }
}

/* Common anode: pins are inverted so "full on" drives the pin low */
static void headlight_bringup(void)
{
    static const int pins[3] = { PIN_LED_R, PIN_LED_G, PIN_LED_B };
    esp_err_t err = esp32_pwm_init(&pwm, pins, 3, HEADLIGHT_PWM_HZ, true);
    if (err != ESP_OK) {
        LOG_E("headlight pwm: %s", esp_err_to_name(err));
        return;
    }
    if (headlight_init(&headlight, esp32_pwm_hal(&pwm), 0, 1, 2) != 0) {
        LOG_E("headlight init");
        return;
    }
    headlight_ok = true;
}

/* The LIS2DW12 needs up to 20 ms after power-up before it answers */
#define ACCEL_INIT_TRIES    5
#define ACCEL_INIT_WAIT_MS  10

static void accel_bringup(void)
{
    int32_t rc = -EIO;
    for (int i = 0; i < ACCEL_INIT_TRIES && rc != 0 && rc != -ENODEV; i++) {
        if (i > 0) {
            vTaskDelay(pdMS_TO_TICKS(ACCEL_INIT_WAIT_MS));
        }
        rc = lis2dw12_init(&accel, esp32_i2c_hal(&i2c), LIS2DW12_ADDR_SA0_HIGH);
    }
    if (rc != 0) {
        LOG_E("accelerometer init: %s", strerror(-rc));
        return;
    }
    accel_ok = true;
    LOG_I("accelerometer: lis2dw12 ok");
}

int32_t board_battery_mv(void)
{
    uint16_t mv;
    if (!gauge_ok || max17048_read_voltage_mv(&gauge, &mv) != 0) {
        return -1;
    }
    return mv;
}

void board_battery(board_battery_s *out)
{
    *out = (board_battery_s){ -1, -1, -1, -1, -1 };
    out->mv = board_battery_mv();
    uint8_t pct;
    if (gauge_ok && max17048_read_soc_percent(&gauge, &pct) == 0) {
        out->percent = pct;
    }
    bq25180_status_s st;
    if (board_charger_status(&st) == 0) {
        out->usb = st.input_good ? 1 : 0;
        out->charging = (st.charge == BQ25180_CHARGE_DONE) ? 2 : (st.charge == BQ25180_CHARGE_NOT_CHARGING) ? 0 : 1;
    }
    int32_t mc;
    if (temperature_ok && tmp1075_read_mc(&temperature, &mc) == 0) {
        out->board_mc = mc;
    }
}

void board_set_button_hook(board_button_hook_t hook)
{
    button_hook = hook;
}

int32_t board_charger_status(bq25180_status_s *st)
{
    if (!charger_ok) {
        return -ENODEV;
    }
    xSemaphoreTake(charger_lock, portMAX_DELAY);
    int32_t rc = bq25180_read_status(&charger, st);
    board_button_hook_t hook = button_hook;
    xSemaphoreGive(charger_lock);
    if (rc == 0 && hook != NULL && (st->wake1 || st->wake2)) {
        hook(st->wake1, st->wake2);     /* the flags clear on read: pass them on */
    }
    return rc;
}

void board_prepare_sleep(void)
{
    charge_prepare_sleep();
    if (headlight_ok) {
        (void)headlight_off(&headlight);
    }
    if (temperature_ok) {
        (void)tmp1075_shutdown(&temperature);
    }
}

bq25180_s *board_charger(void)
{
    return charger_ok ? &charger : NULL;
}

max17048_s *board_gauge(void)
{
    return gauge_ok ? &gauge : NULL;
}

tmp1075_s *board_temperature(void)
{
    return temperature_ok ? &temperature : NULL;
}

headlight_s *board_headlight(void)
{
    return headlight_ok ? &headlight : NULL;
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
        LOG_E("accelerometer spi: %s", esp_err_to_name(err));
        return;
    }

    int32_t rc = adxl362_init(&accel, esp32_spi_hal(&accel_spi));
    if (rc == -ENODEV) {
        adxl362_id_s id = { 0 };
        (void)adxl362_read_id(&accel, &id);
        LOG_E("accelerometer id mismatch: ad 0x%02x mst 0x%02x part 0x%02x (expect 0x%02x 0x%02x 0x%02x)",
              id.devid_ad, id.devid_mst, id.part_id,
              ADXL362_DEVID_AD, ADXL362_DEVID_MST, ADXL362_PART_ID);
        return;
    }
    if (rc != 0) {
        LOG_E("accelerometer init: %s", strerror(-rc));
        return;
    }
    accel_ok = true;
    LOG_I("accelerometer: adxl362 ok");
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

void board_battery(board_battery_s *out)
{
    *out = (board_battery_s){ -1, -1, -1, -1, -1 };
}

void board_set_button_hook(board_button_hook_t hook)
{
    (void)hook;
}

int32_t board_charger_status(bq25180_status_s *st)
{
    (void)st;
    return -ENODEV;
}

void board_prepare_sleep(void)
{
}

bq25180_s *board_charger(void)
{
    return NULL;
}

max17048_s *board_gauge(void)
{
    return NULL;
}

tmp1075_s *board_temperature(void)
{
    return NULL;
}

headlight_s *board_headlight(void)
{
    return NULL;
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
    charger_bringup();
    temperature_bringup();
    gauge_bringup();
    headlight_bringup();
    accel_bringup();
    charge_init();
    board_battery_s b;
    board_battery(&b);
    LOG_I("battery %ld mV %ld%%, usb %s, board %ld mC", (long)b.mv, (long)b.percent,
          (b.usb == 1) ? "yes" : "no", (long)b.board_mc);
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
