/*
 * power.h
 *
 * Deep sleep with wake-on-motion. The ADXL362 watches for motion in its
 * ~270 nA wake-up mode and raises INT1 (D0, LP_GPIO0); ext1 wakes the C6
 * on that level. Waking from deep sleep is a reboot: app_main runs again
 * from the top.
 *
 * Notes:
 * - adxl362_init() must have succeeded first.
 * - Only GPIO0-2 (D0-D2) can wake the C6 from deep sleep on the XIAO.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#ifndef POWER_H
#define POWER_H

#include <stdbool.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Change from the resting position that counts as a tap, in mg. Lower is
 * more sensitive; too low and a passing truck wakes it. */
#define POWER_WAKE_THRESH_MG    150

/* Shake needed to turn it back on after "shutdown", in mg. A deliberate
 * pick-up-and-shake; bumps and door slams stay under it. */
#define POWER_SHAKE_THRESH_MG   500

/* Log why we booted (cold boot, reset, or motion). Call early in app_main. */
void power_log_wake(void);

/* Arm the accelerometer, enable the INT1 wake, and enter deep sleep.
 * Does not return on success; returns the error if arming failed. */
esp_err_t power_deep_sleep(void);

/* Off: deep sleep until a hard shake (POWER_SHAKE_THRESH_MG). Does not
 * return on success. Call from the display task (task_display does, after
 * drawing the off screen) so the panel isn't mid-refresh. */
esp_err_t power_shutdown(void);

/* True on the boot after a shutdown, so the display can treat it like a
 * power-on (splash) rather than a tap wake */
bool power_was_off(void);

#ifdef __cplusplus
}
#endif

#endif /* POWER_H */
