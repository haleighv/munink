/*
 * hal_pwm.h
 *
 * PWM outputs for the portable drivers: a handful of channels, each set
 * by duty in permille (0 to 1000). Polarity is the port's business: the
 * driver always means "1000 = fully on".
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#ifndef HAL_PWM_H
#define HAL_PWM_H

#include <errno.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct hal_pwm_s hal_pwm_s;

struct hal_pwm_s {
    int32_t (*set)(hal_pwm_s *pwm, uint8_t channel, uint16_t permille);
};

static inline int32_t hal_pwm_set(hal_pwm_s *pwm, uint8_t channel, uint16_t permille)
{
    if (pwm == NULL || pwm->set == NULL || permille > 1000) {
        return -EINVAL;
    }
    return pwm->set(pwm, channel, permille);
}

#ifdef __cplusplus
}
#endif

#endif /* HAL_PWM_H */
