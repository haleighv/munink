/*
 * cli_cmds.c
 *
 * Board commands. Each handler prints with cli_printf() and returns
 * CLI_OK, or CLI_ERR_ARGS to have the CLI print its usage line.
 * Add a command: write a cmd_x() and add a row to cli_cmds[].
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#include "cli_cmds.h"
#include "fb.h"
#include "splash.h"
#include "ssd1680.h"
#include "task_led.h"
#include "task_transit.h"
#include "task_wifi.h"

#include <stdlib.h>
#include <string.h>
#include <strings.h>    /* strcasecmp */

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_app_desc.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_system.h"
#include "esp_timer.h"

#define TASKS_MAX   24      /* rows "tasks" can show; ESP-IDF runs ~10 of its own */

static cli_status_t cmd_version(cli_s *cli, int argc, char **argv)
{
    (void)argc;
    (void)argv;
    const esp_app_desc_t *d = esp_app_get_description();
    cli_printf(cli, "%s, ESP-IDF %s, built %s %s\r\n", d->version, d->idf_ver, d->date, d->time);
    return CLI_OK;
}

static cli_status_t cmd_uptime(cli_s *cli, int argc, char **argv)
{
    (void)argc;
    (void)argv;
    uint32_t ms = (uint32_t)(esp_timer_get_time() / 1000);
    cli_printf(cli, "%lu.%03lu s\r\n", (unsigned long)(ms / 1000U), (unsigned long)(ms % 1000U));
    return CLI_OK;
}

static char state_char(eTaskState s)
{
    switch (s) {
    case eRunning:   return 'X';
    case eReady:     return 'R';
    case eBlocked:   return 'B';
    case eSuspended: return 'S';
    case eDeleted:   return 'D';
    default:         return '?';
    }
}

/* uxTaskGetSystemState() needs CONFIG_FREERTOS_USE_TRACE_FACILITY=y */
static cli_status_t cmd_tasks(cli_s *cli, int argc, char **argv)
{
    (void)argc;
    (void)argv;
    static TaskStatus_t st[TASKS_MAX];      /* static: keep it off the CLI stack */

    UBaseType_t n = uxTaskGetSystemState(st, TASKS_MAX, NULL);
    if (n == 0) {
        cli_printf(cli, "more than %d tasks\r\n", TASKS_MAX);
        return CLI_OK;
    }

    cli_printf(cli, "%-16s st prio stack_free(bytes)\r\n", "name");
    for (UBaseType_t i = 0; i < n; i++) {
        cli_printf(cli, "%-16s %c  %4lu %6lu\r\n",
                   st[i].pcTaskName, state_char(st[i].eCurrentState),
                   (unsigned long)st[i].uxCurrentPriority,
                   (unsigned long)st[i].usStackHighWaterMark);
    }
    cli_printf(cli, "st: X running, R ready, B blocked, S suspended, D deleted\r\n");
    return CLI_OK;
}

static cli_status_t cmd_heap(cli_s *cli, int argc, char **argv)
{
    (void)argc;
    (void)argv;
    cli_printf(cli, "free %lu, min ever %lu bytes\r\n",
               (unsigned long)esp_get_free_heap_size(),
               (unsigned long)esp_get_minimum_free_heap_size());
    return CLI_OK;
}

/* Goes through the LED task like everything else, so the CLI and the
 * Wi-Fi task can't fight over the pin. Wi-Fi will take it back on its
 * next state change. */
static cli_status_t cmd_led(cli_s *cli, int argc, char **argv)
{
    led_mode_t mode;
    uint16_t   period = 0;

    if (argc < 2 || argc > 3 || !led_mode_from_str(argv[1], &mode)) {
        return CLI_ERR_ARGS;
    }
    if (argc == 3) {
        char *end;
        unsigned long ms = strtoul(argv[2], &end, 10);
        if (*end != '\0' || ms == 0 || ms > UINT16_MAX) {
            return CLI_ERR_ARGS;
        }
        period = (uint16_t)ms;
    }

    if (!led_set(mode, period)) {
        cli_printf(cli, "led queue full, not sent\r\n");
    }
    return CLI_OK;
}

static cli_status_t cmd_wifi(cli_s *cli, int argc, char **argv)
{
    (void)argc;
    (void)argv;
    wifi_status_s st;
    wifi_get_status(&st);

    if (!st.connected) {
        cli_printf(cli, "not connected (ssid %s), %lu reconnects\r\n",
                   st.ssid, (unsigned long)st.reconnects);
        return CLI_OK;
    }
    esp_ip4_addr_t ip = { .addr = st.ip };
    cli_printf(cli, "connected to %s, ip " IPSTR ", ch %u, rssi %d dBm\r\n",
               st.ssid, IP2STR(&ip), st.channel, st.rssi);
    cli_printf(cli, "%lu reconnects since boot\r\n", (unsigned long)st.reconnects);
    return CLI_OK;
}

/* "bus" shows the last fetch; "bus fetch" asks for a new one. The fetch
 * runs in the transit task, so run "bus" again in a second or two. */
static cli_status_t cmd_bus(cli_s *cli, int argc, char **argv)
{
    if (argc == 2 && strcmp(argv[1], "fetch") == 0) {
        cli_printf(cli, transit_request_fetch() ? "fetching\r\n" : "fetch already pending\r\n");
        return CLI_OK;
    }
    if (argc != 1) {
        return CLI_ERR_ARGS;
    }

    transit_result_s r;
    transit_get(&r);
    if (r.last_err != 0) {
        cli_printf(cli, "last fetch failed: %d\r\n", r.last_err);
    }
    if (!r.valid) {
        cli_printf(cli, "no arrivals yet, try 'bus fetch'\r\n");
        return CLI_OK;
    }
    for (uint8_t i = 0; i < r.arrivals.count; i++) {
        const transit_arrival_s *a = &r.arrivals.arrivals[i];
        cli_printf(cli, "%-4s %3d min  %s\r\n", a->line,
                   transit_minutes_until(&r.arrivals, i), a->dest);
    }
    cli_printf(cli, "fetched at %lu.%03lu s uptime\r\n",
               (unsigned long)(r.fetched_ms / 1000U), (unsigned long)(r.fetched_ms % 1000U));
    return CLI_OK;
}

/* Display bring-up. Runs the panel straight from the CLI task, so a
 * full refresh blocks the prompt for ~3 s. task_display takes this over
 * later. */
static fb_s disp_fb;            /* 4.7 KB, static: too big for the CLI stack */
static bool disp_ready;

static cli_status_t cmd_disp(cli_s *cli, int argc, char **argv)
{
    if (argc != 2) {
        return CLI_ERR_ARGS;
    }

    bool clear = strcmp(argv[1], "clear") == 0;
    bool test  = strcmp(argv[1], "test") == 0;
    bool sleep  = strcmp(argv[1], "sleep") == 0;
    bool splash = strcmp(argv[1], "splash") == 0;
    if (!clear && !test && !sleep && !splash) {
        return CLI_ERR_ARGS;
    }

    if (sleep) {
        esp_err_t err = disp_ready ? ssd1680_sleep() : ESP_OK;
        disp_ready = false;
        cli_printf(cli, "panel asleep (%s)\r\n", esp_err_to_name(err));
        return CLI_OK;
    }

    if (!disp_ready) {
        esp_err_t err = ssd1680_init();
        if (err != ESP_OK) {
            cli_printf(cli, "panel init failed: %s\r\n", esp_err_to_name(err));
            return CLI_OK;
        }
        disp_ready = true;
    }

    fb_clear(&disp_fb, FB_WHITE);
    if (test) {
        /* Big square top-left, small one bottom-right: shows orientation */
        fb_fill_rect(&disp_fb, 8, 8, 40, 40, FB_BLACK);
        fb_fill_rect(&disp_fb, FB_WIDTH - 24, FB_HEIGHT - 24, 16, 16, FB_BLACK);
        /* 2 px frame around the edge: shows nothing is clipped or offset */
        fb_fill_rect(&disp_fb, 0, 0, FB_WIDTH, 2, FB_BLACK);
        fb_fill_rect(&disp_fb, 0, FB_HEIGHT - 2, FB_WIDTH, 2, FB_BLACK);
        fb_fill_rect(&disp_fb, 0, 0, 2, FB_HEIGHT, FB_BLACK);
        fb_fill_rect(&disp_fb, FB_WIDTH - 2, 0, 2, FB_HEIGHT, FB_BLACK);
    }

    cli_printf(cli, "drawing, ~3 s\r\n");
    int64_t t0 = esp_timer_get_time();
    esp_err_t err = ssd1680_write_frame(splash ? splash_frame : disp_fb.buf);
    if (err == ESP_OK) {
        err = ssd1680_refresh_full();
    }
    cli_printf(cli, "%s in %lu ms\r\n", esp_err_to_name(err),
               (unsigned long)((esp_timer_get_time() - t0) / 1000));
    return CLI_OK;
}

static const char *const level_names[] = {
    [ESP_LOG_NONE]    = "none",
    [ESP_LOG_ERROR]   = "error",
    [ESP_LOG_WARN]    = "warn",
    [ESP_LOG_INFO]    = "info",
    [ESP_LOG_DEBUG]   = "debug",
    [ESP_LOG_VERBOSE] = "verbose",
};

/* Sets every tag. ESP_LOGD/V only print if CONFIG_LOG_MAXIMUM_LEVEL
 * compiled them in. */
static cli_status_t cmd_loglevel(cli_s *cli, int argc, char **argv)
{
    if (argc == 2) {
        size_t i;
        for (i = 0; i < sizeof(level_names) / sizeof(level_names[0]); i++) {
            if (strcasecmp(argv[1], level_names[i]) == 0) {
                break;
            }
        }
        if (i == sizeof(level_names) / sizeof(level_names[0])) {
            return CLI_ERR_ARGS;
        }
        esp_log_level_set("*", (esp_log_level_t)i);
    } else if (argc != 1) {
        return CLI_ERR_ARGS;
    }
    cli_printf(cli, "level %s\r\n", level_names[esp_log_level_get("*")]);
    return CLI_OK;
}

static cli_status_t cmd_reset(cli_s *cli, int argc, char **argv)
{
    (void)argc;
    (void)argv;
    cli_printf(cli, "resetting\r\n");
    vTaskDelay(pdMS_TO_TICKS(50));      /* let the line above go out first */
    esp_restart();
    return CLI_OK;                      /* not reached */
}

const cli_cmd_s cli_cmds[] = {
    /* Any order works ("?" sorts its output); kept alphabetical to read easily */
    { "bus",       "bus [fetch]",                             "next arrivals, or fetch new ones",  cmd_bus      },
    { "disp",      "disp <clear|test|splash|sleep>",          "e-paper bring-up",                  cmd_disp     },
    { "heap",      "heap",                                    "heap free now and lowest",          cmd_heap     },
    { "led",       "led <on|off|blink> [ms]",                 "user LED mode",                     cmd_led      },
    { "log_level", "log_level [none|error|warn|info|debug]",  "show or set the log level",         cmd_loglevel },
    { "reset",     "reset",                                   "software reset",                    cmd_reset    },
    { "tasks",     "tasks",                                   "task state, priority, stack free",  cmd_tasks    },
    { "uptime",    "uptime",                                  "time since boot",                   cmd_uptime   },
    { "version",   "version",                                 "git version, IDF version, build time", cmd_version },
    { "wifi",      "wifi",                                    "link state, ip, rssi",              cmd_wifi     },
};

const size_t cli_cmds_count = sizeof(cli_cmds) / sizeof(cli_cmds[0]);
