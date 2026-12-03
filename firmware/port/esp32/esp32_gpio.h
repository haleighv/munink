/*
 * esp32_gpio.h
 *
 * hal_gpio_s on ESP-IDF's GPIO driver: one esp32_gpio_s per pin.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#ifndef ESP32_GPIO_H
#define ESP32_GPIO_H

#include <stdbool.h>
#include "hal_gpio.h"
#include "driver/gpio.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct esp32_gpio_s esp32_gpio_s;

/* Push-pull output, driven to initial right away */
esp_err_t esp32_gpio_init_output(esp32_gpio_s *pin, gpio_num_t num, bool initial);

/* Input, no pulls */
esp_err_t esp32_gpio_init_input(esp32_gpio_s *pin, gpio_num_t num);

/* The generic interface for this pin */
hal_gpio_s *esp32_gpio_hal(esp32_gpio_s *pin);

/* ---------------------------------------------------------------------
 * Internal: allocate one, but don't touch the fields.
 * --------------------------------------------------------------------- */

struct esp32_gpio_s {
    hal_gpio_s hal;         /* first, so a hal_gpio_s * is an esp32_gpio_s * */
    gpio_num_t num;
};

#ifdef __cplusplus
}
#endif

#endif /* ESP32_GPIO_H */
