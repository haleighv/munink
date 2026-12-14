/*
 * task_shake.h
 *
 * Shake task: while the device is on, watches the accelerometer for a
 * deliberate shake and turns the device off (DISP_REQ_OFF: "Off" screen,
 * then deep sleep until the next shake). So a shake turns it on and
 * another shake turns it off.
 *
 * Notes:
 * - Waits SHAKE_ARM_DELAY_MS after boot first, so the shake that woke the
 *   device can't turn it straight back off.
 * - Gesture tuning is in task_shake.c (SHAKE_*); detection is lib/shake.c.
 * - Normal mode only (not created in setup mode).
 * - Deletes itself after asking for the shutdown, or if there's no
 *   accelerometer.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#ifndef TASK_SHAKE_H
#define TASK_SHAKE_H

#ifdef __cplusplus
extern "C" {
#endif

void task_shake(void *arg);

#ifdef __cplusplus
}
#endif

#endif /* TASK_SHAKE_H */
