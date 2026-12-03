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
#include "board.h"
#include "power.h"
#include "task_display.h"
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

/* Display: queued to the display task, which owns the panel */
static cli_status_t cmd_disp(cli_s *cli, int argc, char **argv)
{
    static const char *const names[DISP_REQ_COUNT] = {
        [DISP_REQ_BUS]    = "bus",
        [DISP_REQ_CLEAR]  = "clear",
        [DISP_REQ_TEST]   = "test",
        [DISP_REQ_SPLASH] = "splash",
    };
    if (argc != 2) {
        return CLI_ERR_ARGS;
    }
    for (int i = 0; i < DISP_REQ_COUNT; i++) {
        if (names[i] != NULL && strcmp(argv[1], names[i]) == 0) {   /* OFF is "shutdown" */
            cli_printf(cli, display_request((disp_req_t)i) ? "queued\r\n" : "display busy\r\n");
            return CLI_OK;
        }
    }
    return CLI_ERR_ARGS;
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

/* "accel" turns measurement on and prints one sample; flat on the bench
 * that's about x 0, y 0, z +1000 mg. The accelerometer is only touched
 * from this task (and app_main before the tasks start), so no lock. */
static cli_status_t cmd_accel(cli_s *cli, int argc, char **argv)
{
    hal_accel_s *acc = board_accel();
    adxl362_s *chip = board_adxl362();
    if (acc == NULL || chip == NULL) {
        cli_printf(cli, "no accelerometer (see the boot log)\r\n");
        return CLI_OK;
    }

    int32_t err;
    if (argc == 2 && strcmp(argv[1], "id") == 0) {
        adxl362_id_s id;
        err = adxl362_read_id(chip, &id);
        if (err == 0) {
            cli_printf(cli, "devid_ad 0x%02x, devid_mst 0x%02x, part_id 0x%02x, rev_id 0x%02x\r\n",
                       id.devid_ad, id.devid_mst, id.part_id, id.rev_id);
        }
    } else if (argc == 2 && strcmp(argv[1], "status") == 0) {
        uint8_t status;
        err = adxl362_read_status(chip, &status);
        if (err == 0) {
            cli_printf(cli, "status 0x%02x%s\r\n", status,
                       (status & ADXL362_STATUS_ACT) ? ", activity" : "");
        }
    } else if (argc == 2 && strcmp(argv[1], "stop") == 0) {
        err = hal_accel_stop(acc);
        if (err == 0) {
            cli_printf(cli, "standby\r\n");
        }
    } else if (argc == 1) {
        hal_accel_sample_s s;
        err = hal_accel_start(acc);
        if (err == 0) {
            err = hal_accel_read(acc, &s);
        }
        if (err == 0) {
            cli_printf(cli, "x %5d  y %5d  z %5d mg\r\n", s.x_mg, s.y_mg, s.z_mg);
        }
    } else {
        return CLI_ERR_ARGS;
    }

    if (err != 0) {
        cli_printf(cli, "accel: %s\r\n", strerror((int)-err));
    }
    return CLI_OK;
}

/* Only returns if arming failed. The USB console drops while asleep;
 * the monitor reconnects after the board wakes and reboots. */
static cli_status_t cmd_sleep(cli_s *cli, int argc, char **argv)
{
    (void)argc;
    (void)argv;
    cli_printf(cli, "deep sleep, tap to wake\r\n");
    vTaskDelay(pdMS_TO_TICKS(50));      /* let the line above go out first */
    esp_err_t err = power_deep_sleep();
    cli_printf(cli, "sleep failed: %s\r\n", esp_err_to_name(err));
    return CLI_OK;
}

/* Queued to the display task, which draws the off screen and then shuts
 * down, so a refresh in progress finishes first. Back on: a hard shake. */
static cli_status_t cmd_shutdown(cli_s *cli, int argc, char **argv)
{
    (void)argc;
    (void)argv;
    cli_printf(cli, display_request(DISP_REQ_OFF) ? "shutting down\r\n" : "display busy, try again\r\n");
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
    { "accel",     "accel [id|status|stop]",                  "one x/y/z sample, or chip info",    cmd_accel    },
    { "bus",       "bus [fetch]",                             "next arrivals, or fetch new ones",  cmd_bus      },
    { "disp",      "disp <bus|clear|test|splash>",            "redraw the e-paper",                cmd_disp     },
    { "heap",      "heap",                                    "heap free now and lowest",          cmd_heap     },
    { "led",       "led <on|off|blink> [ms]",                 "user LED mode",                     cmd_led      },
    { "log_level", "log_level [none|error|warn|info|debug]",  "show or set the log level",         cmd_loglevel },
    { "reset",     "reset",                                   "software reset",                    cmd_reset    },
    { "shutdown",  "shutdown",                                "off until shaken, shows an off screen", cmd_shutdown },
    { "sleep",     "sleep",                                   "deep sleep until motion",           cmd_sleep    },
    { "tasks",     "tasks",                                   "task state, priority, stack free",  cmd_tasks    },
    { "uptime",    "uptime",                                  "time since boot",                   cmd_uptime   },
    { "version",   "version",                                 "git version, IDF version, build time", cmd_version },
    { "wifi",      "wifi",                                    "link state, ip, rssi",              cmd_wifi     },
};

const size_t cli_cmds_count = sizeof(cli_cmds) / sizeof(cli_cmds[0]);
