/*
 * task_shake.c
 *
 * Shake task, see task_shake.h.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#define LOG_TAG "shake"
#include "task_shake.h"
#include "board.h"
#include "log.h"
#include "shake.h"
#include "task_display.h"
#include "task_utilities.h"

#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define SHAKE_ARM_DELAY_MS  3000    /* ignore the shake that turned it on */
#define SHAKE_THRESH_MG     800     /* swing away from 1 g. The ADXL362 is at
                                     * +/-2 g, so a vertical shake tops out
                                     * near 1000; keep this under that. */
#define SHAKE_SWINGS        6       /* about three back-and-forths... */
#define SHAKE_WINDOW_MS     1500    /* ...within this long */
#define SHAKE_POLL_MS       20      /* the ADXL362 samples at 100 Hz */

static uint32_t uptime_ms(void)
{
    return (uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS);
}

void task_shake(void *arg)
{
    (void)arg;
    task_sync();

    hal_accel_s *acc = board_accel();
    if (acc == NULL) {
        LOG_W("no accelerometer: shake to turn off is disabled");
        vTaskDelete(NULL);
    }

    vTaskDelay(pdMS_TO_TICKS(SHAKE_ARM_DELAY_MS));
    int32_t rc = hal_accel_start(acc);
    if (rc != 0) {
        LOG_E("accelerometer start: %s", strerror(-rc));
        vTaskDelete(NULL);
    }

    shake_s det;
    shake_init(&det, SHAKE_THRESH_MG, SHAKE_SWINGS, SHAKE_WINDOW_MS);
    LOG_I("watching for a shake to turn off");

    for (;;) {
        hal_accel_sample_s s;
        rc = hal_accel_read(acc, &s);
        if (rc == 0 && shake_feed(&det, s.x_mg, s.y_mg, s.z_mg, uptime_ms())) {
            LOG_I("shaken: turning off");
            /* The display task draws "Off" and calls power_shutdown(),
             * which re-arms the accelerometer for the wake shake. Stop
             * reading so the two don't overlap. */
            if (!display_request(DISP_REQ_OFF)) {
                LOG_W("display queue full, try again");
                continue;
            }
            vTaskDelete(NULL);
        }
        vTaskDelay(pdMS_TO_TICKS(SHAKE_POLL_MS));
    }
}
