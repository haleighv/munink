/*
 * esp32_pwm.c
 *
 * See esp32_pwm.h.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#include "esp32_pwm.h"
#include "driver/ledc.h"

#define PWM_MODE        LEDC_LOW_SPEED_MODE
#define PWM_TIMER       LEDC_TIMER_0
#define PWM_RES         LEDC_TIMER_10_BIT       /* 0 to 1023 */
#define PWM_MAX         1023u

static int32_t set(hal_pwm_s *hal, uint8_t ch, uint16_t permille)
{
    esp32_pwm_s *p = (esp32_pwm_s *)hal;
    if (ch >= p->n) {
        return -EINVAL;
    }
    uint32_t duty = ((uint32_t)permille * PWM_MAX + 500u) / 1000u;
    if (ledc_set_duty(PWM_MODE, (ledc_channel_t)ch, duty) != ESP_OK ||
        ledc_update_duty(PWM_MODE, (ledc_channel_t)ch) != ESP_OK) {
        return -EIO;
    }
    return 0;
}

esp_err_t esp32_pwm_init(esp32_pwm_s *p, const int *pins, uint8_t n, uint32_t freq_hz, bool invert)
{
    if (p == NULL || pins == NULL || n == 0 || n > ESP32_PWM_MAX_CHANNELS) {
        return ESP_ERR_INVALID_ARG;
    }
    p->hal.set = set;
    p->n = n;
    ledc_timer_config_t t = {
        .speed_mode      = PWM_MODE,
        .duty_resolution = PWM_RES,
        .timer_num       = PWM_TIMER,
        .freq_hz         = freq_hz,
        .clk_cfg         = LEDC_AUTO_CLK,
    };
    esp_err_t err = ledc_timer_config(&t);
    for (uint8_t i = 0; i < n && err == ESP_OK; i++) {
        ledc_channel_config_t c = {
            .gpio_num   = pins[i],
            .speed_mode = PWM_MODE,
            .channel    = (ledc_channel_t)i,
            .timer_sel  = PWM_TIMER,
            .duty       = 0,
            .hpoint     = 0,
            .flags.output_invert = invert ? 1 : 0,
        };
        err = ledc_channel_config(&c);
    }
    return err;
}

hal_pwm_s *esp32_pwm_hal(esp32_pwm_s *p)
{
    return &p->hal;
}
