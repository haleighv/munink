/*
 * task_transit.c
 *
 * Transit task, see task_transit.h.
 *
 * Fetch flow:
 *   transit_request_fetch() -> task notification -> fetch_body() over
 *   HTTPS -> gzip_inflate() if it's gzip -> transit_parse() -> store
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#include <stddef.h>
#define LOG_TAG "transit"
#include "task_transit.h"
#include "gzip.h"
#include "log.h"
#include "secrets.h"
#include "task_utilities.h"
#include "task_wifi.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "esp_crt_bundle.h"
#include "esp_http_client.h"

#define TRANSIT_URL_FMT \
    "https://api.511.org/transit/StopMonitoring?api_key=%s&agency=SF&stopCode=%s&format=json"
#define TRANSIT_STOP_CODE   "16729"         /* 31 inbound, toward downtown */

#define BODY_MAX            4096            /* gzip body; 666 B seen for 3 arrivals */
#define JSON_MAX            16384           /* inflated; ~1 KB per arrival */
#define HTTP_TIMEOUT_MS     10000

static TaskHandle_t      transit_task;
static SemaphoreHandle_t result_lock;
static transit_result_s  result;

/* --- Public --- */

bool transit_request_fetch(void)
{
    if (transit_task == NULL) {
        return false;
    }
    /* eSetValueWithoutOverwrite: fails if a request is already pending */
    return xTaskNotify(transit_task, 1, eSetValueWithoutOverwrite) == pdPASS;
}

void transit_get(transit_result_s *out)
{
    xSemaphoreTake(result_lock, portMAX_DELAY);
    *out = result;
    xSemaphoreGive(result_lock);
}

/* --- Fetch --- */

/* GET url into body (cap bytes). Returns 0 and sets *len, or an esp_err_t. */
#define HTTP_STATUS_CODE_OK 200
static int fetch_body(const char *url, uint8_t *body, size_t cap, size_t *len)
{
    *len = 0;

    esp_http_client_config_t cfg = {
        .url               = url,
        .crt_bundle_attach = esp_crt_bundle_attach,   /* trust 511's HTTPS cert */
        .timeout_ms        = HTTP_TIMEOUT_MS,
    };
    esp_http_client_handle_t client = esp_http_client_init(&cfg);
    if (client == NULL) {
        return ESP_ERR_NO_MEM;
    }

    int rc = esp_http_client_open(client, 0);       /* connect + TLS + send GET */
    if (rc != ESP_OK) {
        goto cleanup;                               /* never opened, so no close */
    }

    if (esp_http_client_fetch_headers(client) < 0) {
        rc = ESP_ERR_HTTP_FETCH_HEADER;
        goto close;
    }

    int status = esp_http_client_get_status_code(client);
    if (status != HttpStatus_Ok) {
        LOG_W("http status %d", status);
        rc = ESP_ERR_INVALID_RESPONSE;
        goto close;
    }

    size_t n = 0;
    while (n < cap) {
        int r = esp_http_client_read(client, (char *)body + n, (int)(cap - n));
        if (r < 0) {
            rc = ESP_FAIL;
            goto close;
        }
        if (r == 0) {
            break;                                  /* end of body */
        }
        n += (size_t)r;
    }
    if (n == cap) {
        rc = ESP_ERR_INVALID_SIZE;                  /* filled the buffer, probably more coming */
        goto close;
    }
    *len = n;

close:
    esp_http_client_close(client);
cleanup:
    esp_http_client_cleanup(client);
    return rc;
}

/* One full fetch: download, inflate, parse. Returns 0 or an error code. */
static int fetch_and_parse(transit_arrivals_s *out)
{
    char url[192];
    snprintf(url, sizeof(url), TRANSIT_URL_FMT, TRANSIT_API_KEY, TRANSIT_STOP_CODE);

    /* Heap, not stack: the stack is already carrying tinfl */
    uint8_t *body = malloc(BODY_MAX);
    char    *json = malloc(JSON_MAX);
    int      rc   = ESP_ERR_NO_MEM;

    if (body != NULL && json != NULL) {
        size_t body_len = 0;
        rc = fetch_body(url, body, BODY_MAX, &body_len);

        if (rc == 0) {
            size_t json_len = 0;
            if (gzip_is_gzip(body, body_len)) {
                rc = gzip_inflate(body, body_len, (uint8_t *)json, JSON_MAX, &json_len);
            } else {
                /* Not compressed: use it as-is */
                json_len = (body_len < JSON_MAX) ? body_len : JSON_MAX;
                memcpy(json, body, json_len);
            }
            if (rc == 0) {
                rc = transit_parse(json, json_len, out);
            }
        }
    }

    free(body);
    free(json);
    return rc;
}

/* --- Task --- */

static void initialize(void)
{
    transit_task = xTaskGetCurrentTaskHandle();
    result_lock = xSemaphoreCreateMutex();
    configASSERT(result_lock != NULL);
}

void task_transit(void *arg)
{
    (void)arg;

    initialize();
    task_sync();

    for (;;) {
        (void)ulTaskNotifyTake(pdTRUE, portMAX_DELAY);

        if (!wifi_is_connected()) {
            LOG_W("no wifi, skipping fetch");
            continue;
        }

        transit_arrivals_s arrivals;
        int rc = fetch_and_parse(&arrivals);

        xSemaphoreTake(result_lock, portMAX_DELAY);
        result.last_err = rc;
        result.attempts++;
        if (rc == 0) {
            result.valid      = true;
            result.fetched_ms = (uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS);
            result.arrivals   = arrivals;
        }
        xSemaphoreGive(result_lock);

        if (rc == 0) {
            LOG_I("%u arrivals", arrivals.count);
        } else {
            LOG_W("fetch failed: %d", rc);
        }
    }
}
