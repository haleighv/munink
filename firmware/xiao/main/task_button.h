/*
 * task_button.h
 *
 * Rev A button gestures, and the charger's interrupt line (~INT on IO1),
 * which also keeps the light's charging state current.
 *
 * Two buttons (see lib/button.h):
 * - The rear button on J8 (IO4): read directly, so press and release are
 *   both seen and gestures are instant.
 * - SW2 on the board (and J7, if anything is wired there), on the
 *   charger's TS/MR pin: the charger only reports hold times, so a click
 *   starts its refresh at 0.3 s.
 *
 *   gesture        what it does
 *   down           one white blink
 *   click          refresh the arrivals now
 *   press (2 s)    status screen for 10 s: battery, Wi-Fi, wake time, version
 *   long (5 s)     off: deep sleep; the J8 button or a shake turns it on
 *   hold on boot   setup mode (hold while plugging in, turning on or waking)
 *
 * In setup mode only long press and hold on boot do anything.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2027 haleighv
 * SPDX-License-Identifier: MIT
 */
#ifndef TASK_BUTTON_H
#define TASK_BUTTON_H

#include <stdint.h>
#include "button.h"

#ifdef __cplusplus
extern "C" {
#endif

void task_button(void *arg);

/* For the CLI: act as if the gesture happened */
bool button_simulate(button_gesture_t g);

typedef struct {
    uint32_t         counts[BUTTON_GESTURE_COUNT];
    button_gesture_t last;
    uint32_t         last_ms;       /* uptime of the last gesture */
    uint32_t         interrupts;    /* charger ~INT edges seen */
} button_stats_s;
void button_get_stats(button_stats_s *out);

#ifdef __cplusplus
}
#endif

#endif /* TASK_BUTTON_H */
