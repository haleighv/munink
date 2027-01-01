/*
 * esp32_pwm.h
 *
 * hal_pwm_s on the ESP32 LEDC peripheral: up to four channels on one
 * timer. invert makes "1000 permille" drive the pin low, for LEDs wired
 * common anode (the rev A headlights).
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#ifndef ESP32_PWM_H
#define ESP32_PWM_H

#include <stdbool.h>
#include "hal_pwm.h"
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

#define ESP32_PWM_MAX_CHANNELS 4

typedef struct esp32_pwm_s esp32_pwm_s;

/* pins: n GPIOs, channel i drives pins[i]. freq_hz: e.g. 5000. */
esp_err_t esp32_pwm_init(esp32_pwm_s *pwm, const int *pins, uint8_t n, uint32_t freq_hz, bool invert);

hal_pwm_s *esp32_pwm_hal(esp32_pwm_s *pwm);

/* ---------------------------------------------------------------------
 * Internal: allocate one, but don't touch the fields.
 * --------------------------------------------------------------------- */

struct esp32_pwm_s {
    hal_pwm_s hal;      /* first, so a hal_pwm_s * is an esp32_pwm_s * */
    uint8_t   n;
};

#ifdef __cplusplus
}
#endif

#endif /* ESP32_PWM_H */
