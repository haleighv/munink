/*
 * config.c
 *
 * Device settings, see config.h.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#include "config.h"

#include <ctype.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

typedef const char *(*check_fn_t)(const char *value, size_t len);

typedef struct {
    const char *name;
    size_t      offset;     /* field in config_s */
    size_t      size;       /* field size, including the NUL */
    bool        secret;
    check_fn_t  check;
} key_info_s;

/* --- Validators: NULL if fine, else why not --- */

static bool all_chars(const char *s, int (*pred)(int))
{
    for (; *s != '\0'; s++) {
        if (!pred((unsigned char)*s)) {
            return false;
        }
    }
    return true;
}

static int is_token_char(int c)
{
    return isalnum(c) || c == '-' || c == '_';
}

static int is_printable_ascii(int c)
{
    return c >= 0x20 && c <= 0x7E;
}

static const char *check_ssid(const char *v, size_t len)
{
    (void)v;
    if (len == 0) {
        return "Wi-Fi name is empty";
    }
    if (len > CONFIG_SSID_MAX) {
        return "Wi-Fi name is longer than 32 bytes";
    }
    return NULL;
}

static const char *check_pass(const char *v, size_t len)
{
    if (len == 0) {
        return NULL;                                /* open network */
    }
    if (len == 64 && all_chars(v, isxdigit)) {
        return NULL;                                /* raw 256-bit key */
    }
    if (len < 8 || len > 63) {
        return "Wi-Fi password must be 8 to 63 characters";
    }
    if (!all_chars(v, is_printable_ascii)) {
        return "Wi-Fi password has characters Wi-Fi doesn't allow";
    }
    return NULL;
}

static const char *check_api_key(const char *v, size_t len)
{
    if (len == 0 || len > CONFIG_API_KEY_MAX || !all_chars(v, is_token_char)) {
        return "511 API key should be letters, digits, and dashes";
    }
    return NULL;
}

static const char *check_stop_code(const char *v, size_t len)
{
    if (len == 0 || len > CONFIG_STOP_CODE_MAX || !all_chars(v, isdigit)) {
        return "Stop code should be digits, like 12345";
    }
    return NULL;
}

static const char *check_serial(const char *v, size_t len)
{
    if (len == 0 || len > CONFIG_SERIAL_MAX || !all_chars(v, is_token_char)) {
        return "Serial number should be up to 16 letters, digits, and dashes";
    }
    return NULL;
}

#define FIELD(f)    offsetof(config_s, f), sizeof(((config_s *)0)->f)

static const key_info_s keys[CONFIG_KEY_COUNT] = {
    [CONFIG_WIFI_SSID]  = { "wifi_ssid", FIELD(wifi_ssid), false, check_ssid },
    [CONFIG_WIFI_PASS]  = { "wifi_pass", FIELD(wifi_pass), true,  check_pass },
    [CONFIG_API_KEY]    = { "api_key",   FIELD(api_key),   true,  check_api_key },
    [CONFIG_STOP_CODE]  = { "stop_code", FIELD(stop_code), false, check_stop_code },
    [CONFIG_SERIAL]     = { "serial",    FIELD(serial),    false, check_serial },
};

static char *field(config_s *cfg, config_key_t key)
{
    return (char *)cfg + keys[key].offset;
}

/* --- Public --- */

const char *config_key_name(config_key_t key)
{
    return (key < CONFIG_KEY_COUNT) ? keys[key].name : NULL;
}

bool config_key_from_name(const char *name, config_key_t *key)
{
    for (int k = 0; name != NULL && k < CONFIG_KEY_COUNT; k++) {
        if (strcmp(name, keys[k].name) == 0) {
            *key = (config_key_t)k;
            return true;
        }
    }
    return false;
}

bool config_key_is_secret(config_key_t key)
{
    return key < CONFIG_KEY_COUNT && keys[key].secret;
}

const char *config_get(const config_s *cfg, config_key_t key)
{
    if (cfg == NULL || key >= CONFIG_KEY_COUNT) {
        return "";
    }
    return (const char *)cfg + keys[key].offset;
}

const char *config_check(config_key_t key, const char *value)
{
    if (key >= CONFIG_KEY_COUNT || value == NULL) {
        return "unknown setting";
    }
    return keys[key].check(value, strlen(value));
}

int32_t config_load(hal_kvs_s *kvs, config_s *cfg)
{
    if (cfg == NULL) {
        return -EINVAL;
    }
    memset(cfg, 0, sizeof(*cfg));

    int32_t first_err = 0;
    for (int k = 0; k < CONFIG_KEY_COUNT; k++) {
        int32_t err = hal_kvs_get(kvs, keys[k].name, field(cfg, k), keys[k].size);
        if (err == -ENOENT) {
            continue;
        }
        if (err == 0 && config_check(k, field(cfg, k)) != NULL) {
            err = -EINVAL;                          /* stored by older firmware? */
        }
        if (err != 0) {
            field(cfg, k)[0] = '\0';
            if (first_err == 0) {
                first_err = err;
            }
        }
    }
    return first_err;
}

int32_t config_set(hal_kvs_s *kvs, config_s *cfg, config_key_t key, const char *value)
{
    if (cfg == NULL || key >= CONFIG_KEY_COUNT || value == NULL) {
        return -EINVAL;
    }
    if (config_check(key, value) != NULL) {
        return -EINVAL;
    }
    int32_t err = hal_kvs_set(kvs, keys[key].name, value);
    if (err == 0) {
        snprintf(field(cfg, key), keys[key].size, "%s", value);
    }
    return err;
}

int32_t config_clear(hal_kvs_s *kvs, config_s *cfg, config_key_t key)
{
    if (cfg == NULL || key >= CONFIG_KEY_COUNT) {
        return -EINVAL;
    }
    int32_t err = hal_kvs_erase(kvs, keys[key].name);
    if (err == 0) {
        field(cfg, key)[0] = '\0';
    }
    return err;
}

bool config_is_complete(const config_s *cfg)
{
    return cfg != NULL && cfg->wifi_ssid[0] != '\0' && cfg->api_key[0] != '\0' &&
           cfg->stop_code[0] != '\0';
}
