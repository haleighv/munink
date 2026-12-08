/*
 * settings.h
 *
 * The device's config (config.h) behind a lock, loaded once at boot.
 * Any task can read a copy or change a key.
 *
 * Notes:
 * - settings_init() runs in app_main, after NVS and board_init().
 * - First boot fills in a serial number from the MAC (MUN-XXXXXX).
 * - Dev builds: if secrets.h exists, its values fill in empty keys at
 *   boot, so your own units skip setup. Gift builds leave secrets.h out.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#ifndef SETTINGS_H
#define SETTINGS_H

#include <stdbool.h>
#include <stdint.h>

#include "config.h"
#include "hal_kvs.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Load from kvs, then fill in the serial and any secrets.h defaults */
void settings_init(hal_kvs_s *kvs);

/* Copy of the current settings */
void settings_get(config_s *out);

/* Validate and store. On failure returns a negative errno and, if
 * why != NULL, a short reason for the user. */
int32_t settings_set(config_key_t key, const char *value, const char **why);

/* Remove one key */
int32_t settings_clear(config_key_t key);

/* Remove every key (factory reset). Takes effect fully after a restart. */
int32_t settings_clear_all(void);

/* Wi-Fi, API key, and stop are all set */
bool settings_complete(void);

#ifdef __cplusplus
}
#endif

#endif /* SETTINGS_H */
