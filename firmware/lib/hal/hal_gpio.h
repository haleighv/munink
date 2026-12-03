/*
 * hal_gpio.h
 *
 * One GPIO pin. The port configures direction and pulls when it creates
 * the pin, so a driver only sets or reads a level.
 *
 * Notes:
 * - Levels are electrical (true = high). Active-low pins are the
 *   driver's business.
 * - Returns 0, or a negative errno (-EINVAL, -ENOSYS, -EIO).
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#ifndef HAL_GPIO_H
#define HAL_GPIO_H

#include <errno.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct hal_gpio_s hal_gpio_s;

/* Drive an output pin */
static inline int32_t hal_gpio_set(hal_gpio_s *pin, bool high);

/* Read an input pin */
static inline int32_t hal_gpio_get(hal_gpio_s *pin, bool *high);

/* ---------------------------------------------------------------------
 * Internal: filled in by the port. Callers use the functions above.
 * --------------------------------------------------------------------- */

struct hal_gpio_s {
    int32_t (*set)(hal_gpio_s *pin, bool high);
    int32_t (*get)(hal_gpio_s *pin, bool *high);
};

static inline int32_t hal_gpio_set(hal_gpio_s *pin, bool high)
{
    if (pin == NULL) {
        return -EINVAL;
    }
    if (pin->set == NULL) {
        return -ENOSYS;
    }
    return pin->set(pin, high);
}

static inline int32_t hal_gpio_get(hal_gpio_s *pin, bool *high)
{
    if (pin == NULL || high == NULL) {
        return -EINVAL;
    }
    if (pin->get == NULL) {
        return -ENOSYS;
    }
    return pin->get(pin, high);
}

#ifdef __cplusplus
}
#endif

#endif /* HAL_GPIO_H */
