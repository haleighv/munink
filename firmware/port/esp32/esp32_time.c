/*
 * esp32_time.c
 *
 * hal_time.h on FreeRTOS and esp_timer.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#include "hal_time.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_timer.h"

void hal_delay_ms(uint32_t ms)
{
    /* pdMS_TO_TICKS rounds down (1 ms is 0 ticks at 100 Hz), and a 1-tick
     * delay can end right away if the tick is about to fire: +1 keeps the
     * "at least ms" promise */
    vTaskDelay(pdMS_TO_TICKS(ms) + 1);
}

uint32_t hal_uptime_ms(void)
{
    return (uint32_t)(esp_timer_get_time() / 1000);
}
