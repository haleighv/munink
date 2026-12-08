/*
 * config.h
 *
 * Device settings: Wi-Fi credentials, the 511 API key, the stop, and the
 * serial number. Validated here, stored through a hal_kvs_s. Portable and
 * host-tested; the firmware wraps it with a lock (settings.c).
 *
 * Notes:
 * - Every key is a string. A key that was never set reads as "".
 * - config_check() returns a short reason a value is invalid, suitable
 *   for the CLI or the setup page, or NULL if it's fine.
 * - Not thread-safe: one owner, or a lock around it.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#ifndef CONFIG_H
#define CONFIG_H

#include <stdbool.h>
#include <stdint.h>

#include "hal_kvs.h"

#ifdef __cplusplus
extern "C" {
#endif

#define CONFIG_SSID_MAX         32      /* 802.11 limit, bytes */
#define CONFIG_PASS_MAX         64      /* 8..63 chars, or 64 hex digits */
#define CONFIG_API_KEY_MAX      64
#define CONFIG_STOP_CODE_MAX    8
#define CONFIG_SERIAL_MAX       16

typedef enum {
    CONFIG_WIFI_SSID = 0,
    CONFIG_WIFI_PASS,
    CONFIG_API_KEY,         /* 511.org open data token */
    CONFIG_STOP_CODE,       /* 511 stop code, e.g. 12345 */
    CONFIG_SERIAL,
    CONFIG_KEY_COUNT
} config_key_t;

typedef struct {
    char wifi_ssid[CONFIG_SSID_MAX + 1];
    char wifi_pass[CONFIG_PASS_MAX + 1];
    char api_key[CONFIG_API_KEY_MAX + 1];
    char stop_code[CONFIG_STOP_CODE_MAX + 1];
    char serial[CONFIG_SERIAL_MAX + 1];
} config_s;

/* Key names, as stored and as typed in the CLI ("wifi_ssid", ...) */
const char *config_key_name(config_key_t key);
bool        config_key_from_name(const char *name, config_key_t *key);

/* True for keys that shouldn't be printed (password, API key) */
bool config_key_is_secret(config_key_t key);

/* The value of key in cfg */
const char *config_get(const config_s *cfg, config_key_t key);

/* NULL if value is valid for key, else a short reason */
const char *config_check(config_key_t key, const char *value);

/* Read every key from kvs into cfg. Missing keys read as "". Returns 0,
 * or the first store error other than "not set". */
int32_t config_load(hal_kvs_s *kvs, config_s *cfg);

/* Validate, store, and update cfg. -EINVAL if config_check() fails. */
int32_t config_set(hal_kvs_s *kvs, config_s *cfg, config_key_t key, const char *value);

/* Remove key from the store; it reads as "" afterwards */
int32_t config_clear(hal_kvs_s *kvs, config_s *cfg, config_key_t key);

/* Enough to run: Wi-Fi SSID, API key, and stop code are set */
bool config_is_complete(const config_s *cfg);

#ifdef __cplusplus
}
#endif

#endif /* CONFIG_H */
