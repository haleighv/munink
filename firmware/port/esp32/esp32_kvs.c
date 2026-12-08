/*
 * esp32_kvs.c
 *
 * hal_kvs_s on ESP-IDF NVS, see esp32_kvs.h.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#include "esp32_kvs.h"

#include <string.h>

static int32_t to_errno(esp_err_t err)
{
    switch (err) {
    case ESP_OK:                        return 0;
    case ESP_ERR_NVS_NOT_FOUND:         return -ENOENT;
    case ESP_ERR_NVS_INVALID_LENGTH:    return -ENOSPC;
    case ESP_ERR_NVS_NOT_ENOUGH_SPACE:  return -ENOSPC;
    case ESP_ERR_NVS_KEY_TOO_LONG:      return -EINVAL;
    case ESP_ERR_NVS_INVALID_NAME:      return -EINVAL;
    case ESP_ERR_NVS_VALUE_TOO_LONG:    return -EINVAL;
    default:                            return -EIO;
    }
}

static esp32_kvs_s *from_hal(hal_kvs_s *hal)
{
    return (esp32_kvs_s *)hal;
}

static int32_t get(hal_kvs_s *hal, const char *key, char *out, size_t cap)
{
    size_t len = 0;
    esp_err_t err = nvs_get_str(from_hal(hal)->handle, key, NULL, &len);   /* size, with the NUL */
    if (err != ESP_OK) {
        return to_errno(err);
    }
    if (len > cap) {
        return -ENOSPC;
    }
    return to_errno(nvs_get_str(from_hal(hal)->handle, key, out, &cap));
}

static int32_t set(hal_kvs_s *hal, const char *key, const char *value)
{
    nvs_handle_t h = from_hal(hal)->handle;
    esp_err_t err = nvs_set_str(h, key, value);
    if (err == ESP_OK) {
        err = nvs_commit(h);
    }
    return to_errno(err);
}

static int32_t erase(hal_kvs_s *hal, const char *key)
{
    nvs_handle_t h = from_hal(hal)->handle;
    esp_err_t err = nvs_erase_key(h, key);
    if (err == ESP_ERR_NVS_NOT_FOUND) {
        return 0;
    }
    if (err == ESP_OK) {
        err = nvs_commit(h);
    }
    return to_errno(err);
}

static int32_t erase_all(hal_kvs_s *hal)
{
    nvs_handle_t h = from_hal(hal)->handle;
    esp_err_t err = nvs_erase_all(h);
    if (err == ESP_OK) {
        err = nvs_commit(h);
    }
    return to_errno(err);
}

esp_err_t esp32_kvs_init(esp32_kvs_s *kvs, const char *namespace_name)
{
    if (kvs == NULL || namespace_name == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    memset(kvs, 0, sizeof(*kvs));
    kvs->hal.get       = get;
    kvs->hal.set       = set;
    kvs->hal.erase     = erase;
    kvs->hal.erase_all = erase_all;
    return nvs_open(namespace_name, NVS_READWRITE, &kvs->handle);
}

hal_kvs_s *esp32_kvs_hal(esp32_kvs_s *kvs)
{
    return (kvs == NULL) ? NULL : &kvs->hal;
}
