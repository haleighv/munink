/*
 * task_wifi.c
 *
 * Wi-Fi station task, see task_wifi.h. Started from the ESP-IDF station
 * example; the retry logic moved out of the event handler into this task
 * so a dead AP doesn't turn into a tight reconnect loop.
 *
 * Event flow:
 * - STA_START        -> connect
 * - GOT_IP           -> CONNECTED bit, backoff reset
 * - STA_DISCONNECTED -> DISCONNECTED bit; task waits backoff_ms, then
 *                       reconnects. Backoff doubles up to BACKOFF_MAX_MS.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#define LOG_TAG "wifi"
#include "task_wifi.h"
#include "log.h"
#include "secrets.h"
#include "task_led.h"
#include "task_utilities.h"

#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/task.h"
#include "driver/gpio.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_wifi.h"

#define RF_SW_EN_PIN        GPIO_NUM_3      /* RF switch power, active low */
#define RF_SW_SEL_PIN       GPIO_NUM_14     /* low = onboard antenna, high = U.FL */

#define BACKOFF_MIN_MS      1000
#define BACKOFF_MAX_MS      30000
#define LED_CONNECTING_MS   200             /* fast blink while connecting */

#define BIT_CONNECTED       BIT0
#define BIT_DISCONNECTED    BIT1

static EventGroupHandle_t events;
static volatile bool      connected;
static volatile uint32_t  ip_addr;
static uint32_t           reconnects;

/* --- Event handler (default event loop task, keep short) --- */

static void event_handler(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    (void)arg;

    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        (void)esp_wifi_connect();
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        const wifi_event_sta_disconnected_t *d = data;
        connected = false;
        ip_addr = 0;
        LOG_W("disconnected, reason %u", d->reason);
        xEventGroupSetBits(events, BIT_DISCONNECTED);
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        const ip_event_got_ip_t *e = data;
        ip_addr = e->ip_info.ip.addr;
        connected = true;
        LOG_I("got ip " IPSTR, IP2STR(&e->ip_info.ip));
        xEventGroupSetBits(events, BIT_CONNECTED);
    }
}

/* --- Public --- */

bool wifi_is_connected(void)
{
    return connected;
}

void wifi_get_status(wifi_status_s *out)
{
    memset(out, 0, sizeof(*out));
    out->connected  = connected;
    out->ip         = ip_addr;
    out->reconnects = reconnects;
    strncpy(out->ssid, WIFI_SSID, sizeof(out->ssid) - 1);

    wifi_ap_record_t ap;
    if (connected && esp_wifi_sta_get_ap_info(&ap) == ESP_OK) {
        out->rssi    = ap.rssi;
        out->channel = ap.primary;
    }
}

/* --- Task --- */

static void rf_switch_init(void)
{
    gpio_config_t cfg = {
        .pin_bit_mask = (1ULL << RF_SW_EN_PIN) | (1ULL << RF_SW_SEL_PIN),
        .mode         = GPIO_MODE_OUTPUT,
    };
    ESP_ERROR_CHECK(gpio_config(&cfg));
    gpio_set_level(RF_SW_EN_PIN, 0);
    gpio_set_level(RF_SW_SEL_PIN, 0);
}

static void initialize(void)
{
    events = xEventGroupCreate();
    configASSERT(events != NULL);

    rf_switch_init();

    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_sta();

    wifi_init_config_t init_cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&init_cfg));

    ESP_ERROR_CHECK(esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID,
                                                        event_handler, NULL, NULL));
    ESP_ERROR_CHECK(esp_event_handler_instance_register(IP_EVENT, IP_EVENT_STA_GOT_IP,
                                                        event_handler, NULL, NULL));

    wifi_config_t cfg = {
        .sta = {
            .ssid               = WIFI_SSID,
            .password           = WIFI_PASS,
            .threshold.authmode = WIFI_AUTH_WPA2_PSK,
            .sae_pwe_h2e        = WPA3_SAE_PWE_BOTH,
        },
    };
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &cfg));
}

void task_wifi(void *arg)
{
    (void)arg;

    initialize();
    task_sync();

    /* Start after sync so the LED task is ready for our blink request */
    led_blink(LED_CONNECTING_MS);
    LOG_I("connecting to %s", WIFI_SSID);
    ESP_ERROR_CHECK(esp_wifi_start());      /* STA_START -> connect */

    uint32_t backoff_ms = BACKOFF_MIN_MS;
    for (;;) {
        EventBits_t bits = xEventGroupWaitBits(events, BIT_CONNECTED | BIT_DISCONNECTED,
                                               pdTRUE, pdFALSE, portMAX_DELAY);

        if (bits & BIT_CONNECTED) {
            backoff_ms = BACKOFF_MIN_MS;
            led_on();
        }
        if (bits & BIT_DISCONNECTED) {
            reconnects++;
            led_blink(LED_CONNECTING_MS);
            LOG_I("reconnecting in %lu ms", (unsigned long)backoff_ms);
            vTaskDelay(pdMS_TO_TICKS(backoff_ms));
            backoff_ms = (backoff_ms * 2 > BACKOFF_MAX_MS) ? BACKOFF_MAX_MS : backoff_ms * 2;
            (void)esp_wifi_connect();
        }
    }
}
