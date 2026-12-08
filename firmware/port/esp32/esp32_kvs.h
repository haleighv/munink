/*
 * esp32_kvs.h
 *
 * hal_kvs_s on ESP-IDF NVS: one namespace in the default "nvs" partition.
 *
 * Notes:
 * - nvs_flash_init() must have run first.
 * - Each set/erase commits before returning.
 * - erase_all clears only this namespace, not the Wi-Fi driver's own.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#ifndef ESP32_KVS_H
#define ESP32_KVS_H

#include "hal_kvs.h"
#include "esp_err.h"
#include "nvs.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct esp32_kvs_s esp32_kvs_s;

/* Open (creating if needed) namespace, at most 15 characters */
esp_err_t esp32_kvs_init(esp32_kvs_s *kvs, const char *namespace_name);

/* The generic interface for this store */
hal_kvs_s *esp32_kvs_hal(esp32_kvs_s *kvs);

/* ---------------------------------------------------------------------
 * Internal: allocate one, but don't touch the fields.
 * --------------------------------------------------------------------- */

struct esp32_kvs_s {
    hal_kvs_s    hal;       /* first, so a hal_kvs_s * is an esp32_kvs_s * */
    nvs_handle_t handle;
};

#ifdef __cplusplus
}
#endif

#endif /* ESP32_KVS_H */
