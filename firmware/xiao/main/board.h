/*
 * board.h
 *
 * munink boards (XIAO prototype, rev A): the pin map, and the device instances
 * built on it. The one place that knows which chip is on which pins;
 * everything else gets devices from the board_*() calls below.
 *
 * Notes:
 * - Only GPIO0-2 (D0-D2) can wake the chip from deep sleep, so the
 *   accelerometer interrupt has to live there.
 * - Prototype: GPIO3/14 (RF switch) and GPIO15 (LED) are on-board; the
 *   RF switch is set up here, the LED in task_led.c.
 * - Rev A (CONFIG_MUNINK_REVA): the pin map from hardware/pcb/design.py.
 *   No RF switch (the module's antenna is fixed); IO3 switches the panel
 *   supply; the accelerometer is a LIS2DW12 on I2C.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#ifndef BOARD_H
#define BOARD_H

#include "adxl362.h"
#include "lis2dw12.h"
#include "bq25180.h"
#include "max17048.h"
#include "tmp1075.h"
#include "headlight.h"
#include <stdbool.h>
#include "esp_err.h"
#include "hal_accel.h"
#include "hal_kvs.h"
#include "ssd1680.h"
#include "sdkconfig.h"

/* Board ID, from menuconfig (CONFIG_MUNINK_BOARD). Must match the "board"
 * key in the unit's factory data; see factory.h. */
#define BOARD_ID            CONFIG_MUNINK_BOARD

#if CONFIG_MUNINK_REVA

/* --- munink rev A (hardware/pcb/design.py) --- */

/* SPI2: the panel only (write-only, no MISO) */
#define PIN_SPI_SCK         19
#define PIN_SPI_MOSI        18
#define PIN_SPI_MISO        -1

/* E-paper on J5, powered through the U8 load switch */
#define PIN_EPD_CS          20
#define PIN_EPD_DC          21      /* low = command, high = data */
#define PIN_EPD_RST         22      /* active low */
#define PIN_EPD_BUSY        23      /* high while the panel is busy */
#define PIN_EPD_PWR         3       /* U8 ON: high = panel powered, R11 pulls it off */

/* I2C: LIS2DW12 0x19, MAX17048 0x36, TMP1075 0x48, BQ25180 0x6A */
#define PIN_I2C_SDA         6
#define PIN_I2C_SCL         7
#define I2C_HZ              400000

/* Interrupts (deep-sleep wake pins are GPIO0-7) */
#define PIN_ACCEL_INT1      0       /* LIS2DW12 INT1, push-pull, active high */
#define PIN_CHG_INT         1       /* BQ25180 ~INT, open drain */
#define PIN_SENS_ALERT      2       /* MAX17048 ~ALRT + TMP1075 ALERT, open drain */
#define PIN_BTN2            4       /* J8 button to GND, R20 pull-up: the rear button */

/* Headlights, common anode: low = on.
 * J6 runs A R G B, but the Kingbright LED's legs run R A B G (red by the flat).
 * Each LED is wired with only red and anode crossed, legs 3 and 4 straight
 * across, so the blue leg lands on the board's G line (IO15, 220R) and the
 * green leg on its B line (IO5, 100R). These names are the LED colors, so
 * green drives IO5 and blue drives IO15. */
#define PIN_LED_R           14
#define PIN_LED_G           5
#define PIN_LED_B           15
#define HEADLIGHT_PWM_HZ    5000    /* above flicker, fine for 10-bit LEDC */

/* Turning the panel on from USB alone browns out rev A (the load switch's
 * inrush is more than the charger's input can cover). Only power it when
 * the battery can back the supply up. */
#define BOARD_EPD_MIN_BATT_MV 3300

#define EPD_SPI_HZ          (10 * 1000 * 1000)

#else

/* --- XIAO ESP32C6 prototype --- */

/* Shared SPI bus (SPI2) */
#define PIN_SPI_SCK         19      /* D8 */
#define PIN_SPI_MOSI        18      /* D10 */
#define PIN_SPI_MISO        20      /* D9, accelerometer only */

/* E-paper (DESPI-C02 + GDEY029T94) */
#define PIN_EPD_CS          21      /* D3 */
#define PIN_EPD_DC          22      /* D4: low = command, high = data */
#define PIN_EPD_RST         16      /* D6: active low */
#define PIN_EPD_BUSY        17      /* D7: input, high while the panel is busy */

/* Accelerometer (ADXL362) */
#define PIN_ACCEL_CS        23      /* D5 */
#define PIN_ACCEL_INT1      0       /* D0, LP_GPIO0: deep sleep wake */

/* On-board RF switch (XIAO ESP32C6) */
#define PIN_RF_SW_EN        3       /* RF switch power, active low */
#define PIN_RF_SW_SEL       14      /* low = onboard ceramic antenna, high = U.FL */

/* SPI clocks, under each part's maximum */
#define EPD_SPI_HZ          (10 * 1000 * 1000)
#define ACCEL_SPI_HZ        (5 * 1000 * 1000)

#endif

/* --- Devices --- */

/* Turn on the RF switch (onboard antenna), bring up the settings store,
 * the SPI bus, the display pins, and both chips. The display is
 * only bound (no traffic until ssd1680_power_on()). A missing or
 * miswired accelerometer is logged, and board_accel() then returns NULL;
 * the board still runs without it. Call once, from app_main. */
esp_err_t board_init(void);

/* Settings store (NVS namespace "munink"). NULL if it didn't open. */
hal_kvs_s *board_kvs(void);

/* The e-paper controller. Owned by the display task. */
ssd1680_s *board_epd(void);

/* The wake accelerometer, or NULL if it didn't come up */
hal_accel_s *board_accel(void);

/* The same part, for chip-specific calls (IDs, raw registers). NULL if it
 * didn't come up, or on a board without it. */
adxl362_s *board_adxl362(void);
lis2dw12_s *board_lis2dw12(void);

/* Panel supply on or off. Rev A: on only if the battery is above
 * BOARD_EPD_MIN_BATT_MV (returns false and leaves it off otherwise); off
 * also drives the panel lines low so they can't back-power it. The
 * prototype has no switch: always true. */
bool board_epd_power(bool on);

/* Battery voltage from the fuel gauge in mV, or -1 (no gauge, or the
 * prototype) */
int32_t board_battery_mv(void);

/* Rev A power and sensor parts, or NULL if the part didn't answer at boot
 * or the board doesn't have it (the prototype has none of these). The
 * CLI task and the power code use them; neither runs at the same time as
 * the other, so there's no lock. */
bq25180_s   *board_charger(void);
max17048_s  *board_gauge(void);
tmp1075_s   *board_temperature(void);

/* Rev A button timing, as set in the charger (see lib/button.h) */
#define BOARD_BUTTON_WAKE1_MS   300
#define BOARD_BUTTON_WAKE2_MS   2000
#define BOARD_BUTTON_LONG_S     5

/* The one way to read the charger's status. Its WAKE1/WAKE2 flags clear
 * on read, so every read goes through here and any flags it finds are
 * handed to the button hook (task_button). -ENODEV without a charger. */
int32_t board_charger_status(bq25180_status_s *st);

typedef void (*board_button_hook_t)(bool wake1, bool wake2);
void board_set_button_hook(board_button_hook_t hook);

/* The RGB headlights (both share the three lines). NULL on the prototype.
 * Owned by the LED task: go through task_led.h rather than calling the
 * driver from elsewhere. */
headlight_s *board_headlight(void);

/* Battery summary for "system info" and the display: each field is -1 when
 * unknown. charging: 0 no, 1 yes, 2 done. */
typedef struct {
    int32_t mv;
    int32_t percent;
    int32_t charging;
    int32_t usb;            /* 1 when USB power is good */
    int32_t board_mc;       /* board temperature, milli-degrees C */
} board_battery_s;
void board_battery(board_battery_s *out);

/* Quiet the rev A parts before deep sleep: headlights off, temperature
 * sensor shut down. Safe to call on the prototype (does nothing). */
void board_prepare_sleep(void);

#endif /* BOARD_H */
