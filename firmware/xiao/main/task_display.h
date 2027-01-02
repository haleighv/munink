/*
 * task_display.h
 *
 * Display task: the only code that touches the e-paper panel.
 *
 * Boot: on a cold boot it shows the splash, then fetches arrivals and
 * swaps to them once the splash has been up SPLASH_MIN_MS (1.5 s). After
 * that it refetches and redraws every UPDATE_MS (1 min), using partial
 * refreshes (~0.3 s, no flashing) for every screen change, with a full
 * refresh every FULL_EVERY (30) updates to clear ghosting. The panel sleeps between draws.
 *
 * Notes:
 * - display_request() queues a draw and never blocks. Returns false if
 *   the queue is full.
 * - Task context only.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#ifndef TASK_DISPLAY_H
#define TASK_DISPLAY_H

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    DISP_REQ_BUS = 0,       /* fetch and draw arrivals now */
    DISP_REQ_CLEAR,         /* all white */
    DISP_REQ_TEST,          /* frame + corner squares */
    DISP_REQ_SPLASH,
    DISP_REQ_OFF,           /* draw the off screen, then power_shutdown() */
    DISP_REQ_STATUS,        /* battery, Wi-Fi, wake time, for a while */
    DISP_REQ_OFF_BUTTON,    /* off from the button: deep sleep, button or shake wakes */
    DISP_REQ_LOW_BATTERY,   /* "battery low", then ship mode */
    DISP_REQ_COUNT
} disp_req_t;

void task_display(void *arg);

bool display_request(disp_req_t req);

#ifdef __cplusplus
}
#endif

#endif /* TASK_DISPLAY_H */
