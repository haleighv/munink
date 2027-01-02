/*
 * task_display.c
 *
 * Display task, see task_display.h.
 *
 * Loop: wait on the request queue with a timeout of "time until the next
 * minute update". A request is handled right away; a timeout means it's
 * time to refresh the arrivals.
 *
 * Refresh: the panel keeps two images, the current one and the one
 * before it, and a partial refresh only drives the pixels that differ.
 * So every partial update sends both: `prev` (what's on the glass now)
 * and the new frame. Every screen change is a partial refresh, so there's
 * no black/white strobe. A full refresh (the strobe) only happens when
 * what's on the glass is unknown (power-on or a failed draw), and every
 * FULL_EVERY partials to clean up ghosting.
 *
 * `prev` lives in RTC memory, so it survives deep sleep: after turning
 * back on, the splash is a partial refresh over the "Off" screen.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#define LOG_TAG "display"
#include "task_display.h"
#include "board.h"
#include "bus_view.h"
#include "clock.h"
#include "fb.h"
#include "log.h"
#include "mode.h"
#include "power.h"
#include "splash.h"
#include "task_led.h"
#include "task_setup.h"
#include "task_transit.h"
#include "task_utilities.h"
#include "task_wifi.h"

#include <stdio.h>
#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "esp_app_desc.h"
#include "esp_attr.h"
#include "esp_system.h"

#define SPLASH_MIN_MS       1500        /* splash stays up at least this long */
#define UPDATE_MS           60000       /* refetch + redraw */
#define WIFI_WAIT_MS        20000
#define FETCH_WAIT_MS       15000
#define FULL_EVERY          30          /* partial updates between full refreshes */
#define REQ_QUEUE_DEPTH     4
#define STATUS_SHOW_MS      10000       /* status screen, then back to arrivals */
#define LOW_BATTERY_SHOW_MS 3000        /* red on the light this long before off */

static QueueHandle_t req_queue;
static fb_s          fb;
/* What's on the glass. RTC memory: kept through deep sleep, since the
 * glass keeps its image too. */
static RTC_DATA_ATTR uint8_t prev[FB_BYTES];
static RTC_DATA_ATTR bool    prev_valid;    /* prev matches the glass: partial OK */
static RTC_DATA_ATTR uint8_t partials;

static uint32_t uptime_ms(void)
{
    return (uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS);
}

/* --- Public --- */

bool display_request(disp_req_t req)
{
    if (req >= DISP_REQ_COUNT || req_queue == NULL) {
        return false;
    }
    uint8_t r = (uint8_t)req;
    return xQueueSend(req_queue, &r, 0) == pdPASS;
}

/* --- Panel --- */

/* Wake the panel, draw frame, put it back to sleep */
static void show(const uint8_t *frame)
{
    bool full = !prev_valid || partials >= FULL_EVERY;
    uint32_t t0 = uptime_ms();

    ssd1680_s *epd = board_epd();
    if (!board_epd_power(true)) {
        LOG_W("panel not powered: skipping this draw");
        prev_valid = false;
        return;
    }
    int32_t err = ssd1680_power_on(epd);
    if (err == 0) {
        if (full) {
            err = ssd1680_write_frame(epd, frame);
            if (err == 0) {
                err = ssd1680_refresh_full(epd);
            }
        } else {
            err = ssd1680_write_frames(epd, frame, prev);
            if (err == 0) {
                err = ssd1680_refresh_partial(epd);
            }
        }
    }
    (void)ssd1680_sleep(epd);
    (void)board_epd_power(false);

    if (err != 0) {
        LOG_E("draw failed: %s", strerror(-err));
        prev_valid = false;         /* unknown glass state: next draw is full */
        (void)led_event(LED_EVENT_ERROR);
        return;
    }
    memcpy(prev, frame, FB_BYTES);
    prev_valid = true;
    partials = full ? 0 : partials + 1;
    LOG_I("%s refresh in %lu ms", full ? "full" : "partial", (unsigned long)(uptime_ms() - t0));
}

/* --- Arrivals --- */

static bool wait_for_wifi(void)
{
    for (uint32_t waited = 0; !wifi_is_connected(); waited += 250) {
        if (waited >= WIFI_WAIT_MS) {
            return false;
        }
        vTaskDelay(pdMS_TO_TICKS(250));
    }
    return true;
}

/* Ask for a fetch and wait for its result (good or bad) */
static void fetch(transit_result_s *r)
{
    transit_get(r);
    uint32_t before = r->attempts;

    if (!transit_request_fetch()) {
        LOG_W("fetch already pending");
    }
    for (uint32_t waited = 0; waited < FETCH_WAIT_MS; waited += 100) {
        vTaskDelay(pdMS_TO_TICKS(100));
        transit_get(r);
        if (r->attempts != before) {
            return;
        }
    }
    LOG_W("fetch timed out");
}

/* Battery and wake time in the corner of whatever's in fb */
static void draw_status_corner(void)
{
    board_battery_s b;
    board_battery(&b);
    char woke[12];
    clock_format_hm(clock_wake_utc(), woke, sizeof(woke));
    bus_view_status_s st = { (int)b.percent, woke };
    bus_view_status(&fb, &st);
}

/* Button press: battery, Wi-Fi, wake time, firmware version */
static void draw_status_screen(void)
{
    board_battery_s b;
    board_battery(&b);
    char title[32];
    char woke[12];
    char detail[96];
    if (b.percent >= 0) {
        snprintf(title, sizeof(title), "Battery %ld%%%s", (long)b.percent,
                 (b.charging == 1) ? "+" : "");
    } else {
        snprintf(title, sizeof(title), "munink");
    }
    clock_format_hm(clock_wake_utc(), woke, sizeof(woke));
    snprintf(detail, sizeof(detail), "%s, woke %s, %s", wifi_is_connected() ? "Wi-Fi ok" : "no Wi-Fi",
             woke[0] ? woke : "?", esp_app_get_description()->version);
    bus_view_message(&fb, title, detail);
}

static void update_arrivals(uint32_t not_before_ms)
{
    transit_result_s r;

    if (!wait_for_wifi()) {
        bus_view_message(&fb, "No Wi-Fi", "will keep trying");
    } else {
        fetch(&r);
        if (r.valid) {
            /* Shows the last good fetch even if this one failed; age keeps
             * the minutes honest */
            int64_t age_s = (int64_t)(uptime_ms() - r.fetched_ms) / 1000;
            bus_view_arrivals(&fb, &r.arrivals, age_s);
        } else {
            bus_view_message(&fb, "No bus data", "511 fetch failed, retrying");
        }
    }

    draw_status_corner();

    /* Let the splash stay up SPLASH_MIN_MS */
    uint32_t now = uptime_ms();
    if (now < not_before_ms) {
        vTaskDelay(pdMS_TO_TICKS(not_before_ms - now));
    }
    show(fb.buf);
}

/* --- Task --- */

static void handle(disp_req_t req)
{
    switch (req) {
    case DISP_REQ_BUS:
        update_arrivals(0);
        break;
    case DISP_REQ_CLEAR:
        fb_init(&fb, FB_ROT_LANDSCAPE);
        partials = FULL_EVERY;          /* clear means really clean: full refresh */
        show(fb.buf);
        break;
    case DISP_REQ_TEST:
        fb_init(&fb, FB_ROT_LANDSCAPE);
        fb_fill_rect(&fb, 0, 0, fb_width(&fb), 2, FB_BLACK);
        fb_fill_rect(&fb, 0, fb_height(&fb) - 2, fb_width(&fb), 2, FB_BLACK);
        fb_fill_rect(&fb, 0, 0, 2, fb_height(&fb), FB_BLACK);
        fb_fill_rect(&fb, fb_width(&fb) - 2, 0, 2, fb_height(&fb), FB_BLACK);
        fb_fill_rect(&fb, 8, 8, 40, 40, FB_BLACK);                          /* top-left */
        fb_draw_text(&fb, 56, 16, &font_bold22, "top left", FB_BLACK);
        show(fb.buf);
        break;
    case DISP_REQ_SPLASH:
        show(splash_frame);
        break;
    case DISP_REQ_OFF:
        /* E-paper keeps its image unpowered, so say it's off rather than
         * leave stale arrivals on the glass */
#ifdef PIN_BTN2
        bus_view_message(&fb, "Off", "press the button or shake");
#else
        bus_view_message(&fb, "Off", "shake to turn on");
#endif
        show(fb.buf);
        if (power_shutdown() != ESP_OK) {
            bus_view_message(&fb, "Shutdown failed", "see the log");
            show(fb.buf);
        }
        break;
    case DISP_REQ_STATUS:
        draw_status_screen();
        show(fb.buf);
        break;
    case DISP_REQ_OFF_BUTTON:
        /* Deep sleep rather than the charger's ship mode: the J8 button
         * can wake the C6, but not the charger */
        bus_view_message(&fb, "Off", "press the button to turn on");
        show(fb.buf);
        if (power_shutdown() != ESP_OK) {
            bus_view_message(&fb, "Shutdown failed", "see the log");
            show(fb.buf);
        }
        break;
    case DISP_REQ_LOW_BATTERY: {
        uint32_t t0 = uptime_ms();
        bus_view_message(&fb, "Battery low", "plug in USB to charge");
        show(fb.buf);
        uint32_t spent = uptime_ms() - t0;
        if (spent < LOW_BATTERY_SHOW_MS) {
            vTaskDelay(pdMS_TO_TICKS(LOW_BATTERY_SHOW_MS - spent));
        }
        esp_err_t err = power_ship_mode();
        if (err == ESP_ERR_INVALID_STATE) {
            LOG_I("USB plugged in: staying on");
            break;
        }
        LOG_W("ship mode: %s, shake-off instead", esp_err_to_name(err));
        if (power_shutdown() != ESP_OK) {
            LOG_E("shutdown failed");
        }
        break;
    }
    default:
        LOG_W("unknown request %d", (int)req);
        break;
    }
}

static void initialize(void)
{
    req_queue = xQueueCreate(REQ_QUEUE_DEPTH, sizeof(uint8_t));
    configASSERT(req_queue != NULL);

    /* Only a deep sleep wake keeps RTC memory and the glass in step */
    if (esp_reset_reason() != ESP_RST_DEEPSLEEP) {
        prev_valid = false;
        partials   = 0;
    }
}

/* Setup mode: show how to set up, then only redraw on request */
static void run_setup_screen(void)
{
    char ap[33];
    setup_ap_ssid(ap, sizeof(ap));
    bus_view_setup(&fb, ap, SETUP_HOST);
    show(fb.buf);

    for (;;) {
        uint8_t req;
        if (xQueueReceive(req_queue, &req, portMAX_DELAY) == pdPASS) {
            if (req == DISP_REQ_BUS) {
                bus_view_setup(&fb, ap, SETUP_HOST);    /* no arrivals in setup mode */
                show(fb.buf);
            } else {
                handle((disp_req_t)req);
            }
        }
    }
}

void task_display(void *arg)
{
    (void)arg;

    initialize();
    task_sync();

    if (mode_get() == MODE_SETUP) {
        run_setup_screen();             /* does not return */
    }

    /* Splash on power-up (or turning on after "shutdown"); tap wakes go
     * straight to arrivals */
    uint32_t splash_until = 0;
    if (esp_reset_reason() != ESP_RST_DEEPSLEEP || power_was_off()) {
        show(splash_frame);
        splash_until = uptime_ms() + SPLASH_MIN_MS;
    }
    update_arrivals(splash_until);

    uint32_t next_update = uptime_ms() + UPDATE_MS;
    for (;;) {
        uint32_t now  = uptime_ms();
        uint32_t wait = (next_update > now) ? next_update - now : 0;

        uint8_t req;
        if (xQueueReceive(req_queue, &req, pdMS_TO_TICKS(wait)) == pdPASS) {
            handle((disp_req_t)req);
            if (req == DISP_REQ_BUS) {
                next_update = uptime_ms() + UPDATE_MS;
            } else if (req == DISP_REQ_STATUS) {
                next_update = uptime_ms() + STATUS_SHOW_MS;     /* then back to arrivals */
            }
        } else {
            update_arrivals(0);
            next_update = uptime_ms() + UPDATE_MS;
        }
    }
}
