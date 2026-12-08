/*
 * mode.h
 *
 * What the device boots into. Picked once at boot, before the tasks
 * start; changing mode is a restart.
 *
 *   MODE_NORMAL  fetch and show arrivals
 *   MODE_SETUP   setup access point + web page, setup screen
 *
 * Setup is chosen when settings are incomplete, or when something asked
 * for it (the "setup" CLI command; a button later) just before a restart.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#ifndef MODE_H
#define MODE_H

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    MODE_NORMAL = 0,
    MODE_SETUP,
} app_mode_t;

/* Decide this boot's mode. Call once, after settings_init(). */
void mode_init(void);

app_mode_t  mode_get(void);
const char *mode_name(app_mode_t mode);

/* Restart into setup mode. Does not return. */
void mode_restart_into_setup(void);

/* Restart into whatever the settings call for. Does not return. */
void mode_restart(void);

#ifdef __cplusplus
}
#endif

#endif /* MODE_H */
