/*
 * esp32_gpio.c
 *
 * hal_gpio_s on ESP-IDF's GPIO driver, see esp32_gpio.h.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#include "esp32_gpio.h"

#include <string.h>

static int32_t set(hal_gpio_s *hal, bool high)
{
    esp32_gpio_s *pin = (esp32_gpio_s *)hal;
    return (gpio_set_level(pin->num, high ? 1 : 0) == ESP_OK) ? 0 : -EIO;
}

static int32_t get(hal_gpio_s *hal, bool *high)
{
    esp32_gpio_s *pin = (esp32_gpio_s *)hal;
    *high = gpio_get_level(pin->num) != 0;
    return 0;
}

static esp_err_t init(esp32_gpio_s *pin, gpio_num_t num, gpio_mode_t mode)
{
    if (pin == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    memset(pin, 0, sizeof(*pin));
    pin->num = num;
    pin->hal.set = set;
    pin->hal.get = get;

    gpio_config_t cfg = {
        .pin_bit_mask = 1ULL << num,
        .mode         = mode,
    };
    return gpio_config(&cfg);
}

esp_err_t esp32_gpio_init_output(esp32_gpio_s *pin, gpio_num_t num, bool initial)
{
    /* Set the level first so the pin doesn't glitch when it turns on */
    gpio_set_level(num, initial ? 1 : 0);
    return init(pin, num, GPIO_MODE_OUTPUT);
}

esp_err_t esp32_gpio_init_input(esp32_gpio_s *pin, gpio_num_t num)
{
    return init(pin, num, GPIO_MODE_INPUT);
}

hal_gpio_s *esp32_gpio_hal(esp32_gpio_s *pin)
{
    return (pin == NULL) ? NULL : &pin->hal;
}
