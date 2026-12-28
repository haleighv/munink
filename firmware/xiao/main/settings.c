/*
 * settings.c
 *
 * Locked wrapper around config.h, see settings.h.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#define LOG_TAG "settings"
#include "settings.h"
#include "factory.h"
#include "log.h"

#include <stdio.h>
#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "esp_mac.h"

#if __has_include("secrets.h")
#include "secrets.h"
#endif

static SemaphoreHandle_t lock;
static hal_kvs_s        *store;
static config_s          cfg;

/* Set key only if it's empty. Used for first-boot defaults. */
static void default_value(config_key_t key, const char *value)
{
    if (config_get(&cfg, key)[0] != '\0') {
        return;
    }
    int32_t err = config_set(store, &cfg, key, value);
    if (err != 0) {
        LOG_W("default for %s not stored: %s", config_key_name(key), strerror((int)-err));
    } else {
        LOG_I("%s set from defaults", config_key_name(key));
    }
}

void settings_init(hal_kvs_s *kvs)
{
    lock = xSemaphoreCreateMutex();
    configASSERT(lock != NULL);
    store = kvs;

    int32_t err = config_load(store, &cfg);
    if (err != 0) {
        LOG_W("load: %s (bad keys read as empty)", strerror((int)-err));
    }

    uint8_t mac[6];
    if (esp_read_mac(mac, ESP_MAC_WIFI_STA) == ESP_OK) {
        char serial[CONFIG_SERIAL_MAX + 1];
        snprintf(serial, sizeof(serial), "MUN-%02X%02X%02X", mac[3], mac[4], mac[5]);
        default_value(CONFIG_SERIAL, serial);
    }

    /* The factory API key is the default, kept in RAM only: a key saved
     * with "config set api_key" (or the setup page) wins, and clearing
     * that falls back to this one on the next boot */
    if (cfg.api_key[0] == '\0' && factory_api_key()[0] != '\0') {
        snprintf(cfg.api_key, sizeof(cfg.api_key), "%s", factory_api_key());
        LOG_I("api_key from factory data");
    }

#ifdef WIFI_SSID
    default_value(CONFIG_WIFI_SSID, WIFI_SSID);
#endif
#ifdef WIFI_PASS
    default_value(CONFIG_WIFI_PASS, WIFI_PASS);
#endif
#ifdef TRANSIT_API_KEY
    default_value(CONFIG_API_KEY, TRANSIT_API_KEY);
#endif
#ifdef STOP_CODE
    default_value(CONFIG_STOP_CODE, STOP_CODE);
#endif

    LOG_I("serial %s, %s", cfg.serial, config_is_complete(&cfg) ? "configured" : "needs setup");
}

void settings_get(config_s *out)
{
    xSemaphoreTake(lock, portMAX_DELAY);
    *out = cfg;
    xSemaphoreGive(lock);
}

int32_t settings_set(config_key_t key, const char *value, const char **why)
{
    const char *reason = config_check(key, value);
    if (why != NULL) {
        *why = reason;
    }
    if (reason != NULL) {
        return -EINVAL;
    }

    xSemaphoreTake(lock, portMAX_DELAY);
    int32_t err = config_set(store, &cfg, key, value);
    xSemaphoreGive(lock);

    if (err != 0 && why != NULL) {
        *why = "couldn't save to flash";
    }
    return err;
}

int32_t settings_clear(config_key_t key)
{
    xSemaphoreTake(lock, portMAX_DELAY);
    int32_t err = config_clear(store, &cfg, key);
    xSemaphoreGive(lock);
    return err;
}

int32_t settings_clear_all(void)
{
    xSemaphoreTake(lock, portMAX_DELAY);
    int32_t err = hal_kvs_erase_all(store);
    if (err == 0) {
        memset(&cfg, 0, sizeof(cfg));
    }
    xSemaphoreGive(lock);
    return err;
}

bool settings_complete(void)
{
    xSemaphoreTake(lock, portMAX_DELAY);
    bool done = config_is_complete(&cfg);
    xSemaphoreGive(lock);
    return done;
}
