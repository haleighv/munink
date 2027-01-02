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
#define POWER_SHAKE_THRESH_MG   800

/* Backup wake from deep sleep, in seconds. If the accelerometer loses its
 * settings while the chip sleeps (a battery that ran flat browns it out,
 * but the chip's RTC hangs on), INT1 never fires and only the reset button
 * would bring the unit back. This timer re-arms it instead. */
#define POWER_CHECK_S           (60 * 60)

/* The same while on USB power: the charging temperature limits only run
 * while awake, so recheck them every 10 minutes */
#define POWER_CHECK_CHARGING_S  (10 * 60)

/* Log why we booted (cold boot, reset, motion, or the backup timer). Call
 * early in app_main. */
void power_log_wake(void);

/* On a backup timer wake (no motion), re-arm the accelerometer and go back
 * to sleep in the same mode (asleep or off) without starting anything
 * else. Call after board_init(). Returns at once on any other boot, or if
 * the accelerometer can't be re-armed (then the unit boots normally, so
 * it's awake and reachable instead of stranded). */
void power_check_wake(void);

/* Arm the accelerometer, enable the INT1 wake, and enter deep sleep.
 * Does not return on success; returns the error if arming failed. */
esp_err_t power_deep_sleep(void);

/* Off: deep sleep until a hard shake (POWER_SHAKE_THRESH_MG), or on rev A
 * the J8 button (which also wakes it from the ordinary deep sleep). Does not
 * return on success. Call from the display task (task_display does, after
 * drawing the off screen) so the panel isn't mid-refresh. */
esp_err_t power_shutdown(void);

/* Rev A: off for good, drawing about 3 uA, until the button is pressed or
 * USB is plugged in (the charger's ship mode). Doesn't return on success.
 * ESP_ERR_INVALID_STATE if USB is in, or if power is still up
 * POWER_SHIP_WAIT_MS later (USB came back, or a flaky connection);
 * ESP_ERR_NOT_SUPPORTED without a charger (the prototype). */
#define POWER_SHIP_WAIT_MS  3000
esp_err_t power_ship_mode(void);

/* True on the boot after a shutdown, so the display can treat it like a
 * power-on (splash) rather than a tap wake */
bool power_was_off(void);

#ifdef __cplusplus
}
#endif

#endif /* POWER_H */
