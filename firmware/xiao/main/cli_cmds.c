/*
 * cli_cmds.c
 *
 * Board commands. Each handler prints with cli_printf() and returns
 * CLI_OK, or CLI_ERR_ARGS to have the CLI print its usage line.
 * Add a command: write a cmd_x() and add a row to the table for its
 * module (sys_rows, flash_rows) or to root_rows, with the lowest level
 * that should see it:
 * - user: what a locked unit shows, status and setup only
 * - diag: diagnostics, after "unlock <password>"
 * - dev:  everything; dev builds start here, release builds never get it
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#include "cli_cmds.h"
#include "board.h"
#include "charge.h"
#include "cli_power.h"
#include "crash.h"
#include "factory.h"
#include "log_sink.h"
#include "mode.h"
#include "power.h"
#include "settings.h"
#include "task_display.h"
#include "task_led.h"
#if CONFIG_MUNINK_REVA
#include "task_button.h"
#endif
#include "task_transit.h"
#include "task_wifi.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>    /* strcasecmp */
#include <time.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_app_desc.h"
#include "esp_core_dump.h"
#include "esp_efuse.h"
#include "esp_ota_ops.h"
#include "esp_partition.h"
#include "esp_secure_boot.h"
#include "esp_log.h"
#include "esp_mac.h"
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

/* Goes through the LED task like everything else. on/off/blink/color
 * take the light over until "led auto"; net/power/event feed the pattern
 * as if the state had changed, to try each look (the real state takes
 * over again at its next change). */
static cli_status_t cmd_led(cli_s *cli, int argc, char **argv)
{
    led_mode_t mode;
    uint16_t   period = 0;

    if (argc == 1 || (argc == 2 && strcmp(argv[1], "status") == 0)) {
        led_status_s st;
        led_get_status(&st);
        if (st.manual) {
            cli_printf(cli, "by hand: %s (\"led auto\" to hand back)\r\n", led_mode_name(st.mode));
        }
        cli_printf(cli, "net %s, power %s, event %s\r\n", led_net_name(st.net), led_power_name(st.power),
                   led_event_name(st.event));
        return CLI_OK;
    }
    if (argc == 2 && strcmp(argv[1], "auto") == 0) {
        (void)led_auto();
        return CLI_OK;
    }
    if (argc == 3 && strcmp(argv[1], "event") == 0) {
        led_event_t ev;
        if (!led_event_from_str(argv[2], &ev)) {
            cli_printf(cli, "events: fetched button error low-battery\r\n");
            return CLI_OK;
        }
        (void)led_auto();
        (void)led_event(ev);
        return CLI_OK;
    }
    if (argc == 3 && strcmp(argv[1], "net") == 0) {
        static const char *const nets[] = { "none", "connecting", "connected", "setup" };
        for (int i = 0; i < 4; i++) {
            if (strcmp(argv[2], nets[i]) == 0) {
                (void)led_auto();
                (void)led_set_net((led_net_t)i);
                return CLI_OK;
            }
        }
        cli_printf(cli, "net: none connecting connected setup\r\n");
        return CLI_OK;
    }
    if (argc == 3 && strcmp(argv[1], "power") == 0) {
        static const char *const powers[] = { "battery", "charging", "full" };
        for (int i = 0; i < 3; i++) {
            if (strcmp(argv[2], powers[i]) == 0) {
                (void)led_auto();
                (void)led_set_power((led_power_t)i);
                return CLI_OK;
            }
        }
        cli_printf(cli, "power: battery charging full\r\n");
        return CLI_OK;
    }

    if (argc >= 2 && (strcmp(argv[1], "color") == 0 || strcmp(argv[1], "brightness") == 0)) {
        if (!led_has_color()) {
            cli_printf(cli, "this board's LED has no color or brightness\r\n");
            return CLI_OK;
        }
        char *end;
        if (strcmp(argv[1], "brightness") == 0) {
            unsigned long pct = (argc == 3) ? strtoul(argv[2], &end, 10) : 101;
            if (argc != 3 || *end != '\0' || pct > 100) {
                return CLI_ERR_ARGS;
            }
            (void)led_set_brightness((uint8_t)pct);
            return CLI_OK;
        }
        headlight_rgb_s c;
        if (argc == 3 && (strncasecmp(argv[2], "0x", 2) == 0 || argv[2][0] == '#')) {
            const char *hex = argv[2] + ((argv[2][0] == '#') ? 1 : 2);
            unsigned long v = strtoul(hex, &end, 16);
            if (strlen(hex) != 6 || *end != '\0') {
                return CLI_ERR_ARGS;
            }
            c = (headlight_rgb_s){ (uint8_t)(v >> 16), (uint8_t)(v >> 8), (uint8_t)v };
        } else if (argc == 3) {
            if (headlight_color_by_name(argv[2], &c) != 0) {
                cli_printf(cli, "colors: off white red green blue amber yellow cyan magenta, 0xrrggbb, or r g b\r\n");
                return CLI_OK;
            }
        } else if (argc == 5) {
            unsigned long v[3];
            for (int i = 0; i < 3; i++) {
                v[i] = strtoul(argv[2 + i], &end, 10);
                if (*end != '\0' || v[i] > 255) {
                    return CLI_ERR_ARGS;
                }
            }
            c = (headlight_rgb_s){ (uint8_t)v[0], (uint8_t)v[1], (uint8_t)v[2] };
        } else {
            return CLI_ERR_ARGS;
        }
        (void)led_set_color(c);
        return CLI_OK;
    }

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

#if CONFIG_MUNINK_REVA
/* Gesture counts, or act out one without touching the button */
static cli_status_t cmd_button(cli_s *cli, int argc, char **argv)
{
    if (argc == 2) {
        button_gesture_t g;
        if (!button_gesture_from_str(argv[1], &g)) {
            return CLI_ERR_ARGS;
        }
        cli_printf(cli, "%s\r\n", button_simulate(g) ? "sent" : "button task not running");
        return CLI_OK;
    }
    if (argc != 1) {
        return CLI_ERR_ARGS;
    }
    button_stats_s st;
    button_get_stats(&st);
    for (int i = 1; i < BUTTON_GESTURE_COUNT; i++) {
        cli_printf(cli, "%-13s %lu\r\n", button_gesture_name((button_gesture_t)i), (unsigned long)st.counts[i]);
    }
    cli_printf(cli, "%-13s %lu\r\n", "interrupts", (unsigned long)st.interrupts);
    if (st.last != BUTTON_NONE) {
        uint32_t ago = (uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS) - st.last_ms;
        cli_printf(cli, "last: %s, %lu.%lu s ago\r\n", button_gesture_name(st.last),
                   (unsigned long)(ago / 1000), (unsigned long)(ago % 1000 / 100));
    }
    return CLI_OK;
}
#endif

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
        [DISP_REQ_STATUS] = "status",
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
/* --- log: the flash log --- */

typedef struct {
    cli_s   *cli;
    uint32_t index, from;       /* print records index >= from */
    int32_t  boot;              /* -1: any */
    uint32_t shown;
} logs_walk_s;

static bool logs_count(const flashlog_rec_s *r, void *arg)
{
    logs_walk_s *w = arg;
    if (w->boot < 0 || r->boot == (uint16_t)w->boot) {
        w->index++;
    }
    return true;
}

static bool logs_print(const flashlog_rec_s *r, void *arg)
{
    logs_walk_s *w = arg;
    if (w->boot >= 0 && r->boot != (uint16_t)w->boot) {
        return true;
    }
    if (w->index++ < w->from) {
        return true;
    }
    char when[48] = "-";
    if (r->utc_ms != 0) {
        time_t t = (time_t)(r->utc_ms / 1000);
        struct tm lt;
        localtime_r(&t, &lt);
        snprintf(when, sizeof(when), "%04d-%02d-%02d %02d:%02d:%02d.%03d", lt.tm_year + 1900, lt.tm_mon + 1,
                 lt.tm_mday, lt.tm_hour, lt.tm_min, lt.tm_sec, (int)(r->utc_ms % 1000));
    }
    cli_printf(w->cli, "b%-4u %-23s (%8lu) %c %s\r\n", r->boot, when, (unsigned long)r->uptime_ms, r->level,
               r->text);
    w->shown++;
    return true;
}

static void logs_list(cli_s *cli, int32_t boot, uint32_t last)
{
    logs_walk_s w = { cli, 0, 0, boot, 0 };
    if (log_sink_walk(logs_count, &w) < 0) {
        cli_printf(cli, "no flash log on this unit\r\n");
        return;
    }
    uint32_t total = w.index;
    w.from = (last != 0 && total > last) ? total - last : 0;
    w.index = 0;
    (void)log_sink_walk(logs_print, &w);
    if (w.shown == 0) {
        cli_printf(cli, "no lines\r\n");
    }
}

static cli_status_t cmd_logs(cli_s *cli, int argc, char **argv)
{
    char *end;
    if (argc == 1 || (argc == 2 && strcmp(argv[1], "info") == 0)) {
        log_sink_info_s in;
        log_sink_info(&in);
        flashlog_stats_s st;
        if (log_sink_stats(&st) != 0) {
            cli_printf(cli, "no flash log on this unit\r\n");
            return CLI_OK;
        }
        cli_printf(cli, "%-14s %lu of %lu KB\r\n", "flash used", (unsigned long)(st.bytes_used / 1024),
                   (unsigned long)(in.partition_bytes / 1024));
        cli_printf(cli, "%-14s %lu (boots %u to %u)\r\n", "lines", (unsigned long)st.records, st.oldest_boot,
                   st.newest_boot);
        cli_printf(cli, "%-14s %u\r\n", "this boot", log_sink_boot());
        cli_printf(cli, "%-14s %lu bytes\r\n", "waiting in RAM", (unsigned long)in.staged_bytes);
        cli_printf(cli, "%-14s %lu\r\n", "lost (RAM full)", (unsigned long)in.dropped);
        if (in.kept_from_reset) {
            cli_printf(cli, "%-14s %lu lines\r\n", "saved at boot", (unsigned long)in.kept_from_reset);
        }
        return CLI_OK;
    }
    if (strcmp(argv[1], "show") == 0 && argc <= 3) {
        unsigned long n = (argc == 3) ? strtoul(argv[2], &end, 10) : 40;
        if (argc == 3 && (*end != '\0' || n == 0)) {
            return CLI_ERR_ARGS;
        }
        logs_list(cli, -1, (uint32_t)n);
        return CLI_OK;
    }
    if (argc == 2 && strcmp(argv[1], "dump") == 0) {
        logs_list(cli, -1, 0);      /* every line in flash, oldest first */
        return CLI_OK;
    }
    if (strcmp(argv[1], "boot") == 0 && argc <= 3) {
        long b = (argc == 3) ? strtol(argv[2], &end, 10) : (long)log_sink_boot() - 1;
        if ((argc == 3 && *end != '\0') || b < 0) {
            return CLI_ERR_ARGS;
        }
        logs_list(cli, (int32_t)b, 0);
        return CLI_OK;
    }
    if (argc == 2 && strcmp(argv[1], "flush") == 0) {
        log_sink_flush();
        cli_printf(cli, "written\r\n");
        return CLI_OK;
    }
    if (argc == 2 && strcmp(argv[1], "erase") == 0) {
        cli_printf(cli, log_sink_erase() == 0 ? "erased\r\n" : "erase failed\r\n");
        return CLI_OK;
    }
    return CLI_ERR_ARGS;
}

static cli_status_t cmd_log(cli_s *cli, int argc, char **argv)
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

/* "accelerometer" turns measurement on and prints one sample; flat on the bench
 * that's about x 0, y 0, z +1000 mg. The accelerometer is only touched
 * from this task (and app_main before the tasks start), so no lock. */
static cli_status_t cmd_accel(cli_s *cli, int argc, char **argv)
{
    hal_accel_s *acc = board_accel();
    adxl362_s *chip = board_adxl362();
    lis2dw12_s *lis = board_lis2dw12();
    if (acc == NULL) {
        cli_printf(cli, "no accelerometer (see the boot log)\r\n");
        return CLI_OK;
    }

    int32_t err;
    if (lis != NULL && argc == 2 && strcmp(argv[1], "id") == 0) {
        uint8_t who;
        err = lis2dw12_read_reg(lis, 0x0F, &who);
        if (err == 0) {
            cli_printf(cli, "lis2dw12 who_am_i 0x%02x (expect 0x44)\r\n", who);
        }
    } else if (lis != NULL && argc == 2 && strcmp(argv[1], "status") == 0) {
        uint8_t st, wu;
        err = lis2dw12_read_reg(lis, 0x27, &st);
        if (err == 0) {
            err = lis2dw12_read_reg(lis, 0x38, &wu);
        }
        if (err == 0) {
            cli_printf(cli, "status 0x%02x, wake_up_src 0x%02x%s\r\n", st, wu, (wu & 0x08) ? ", motion" : "");
        }
    } else if (lis != NULL && argc == 2 && strcmp(argv[1], "temperature") == 0) {
        int32_t mc;
        err = lis2dw12_read_temperature_mc(lis, &mc);
        if (err == 0) {
            cli_printf(cli, "accelerometer die %ld.%01ld C (rough: +/- a few degrees)\r\n",
                       (long)(mc / 1000), (long)(labs(mc) % 1000 / 100));
        }
    } else if (lis != NULL && argc == 2 && strcmp(argv[1], "events") == 0) {
        lis2dw12_events_s ev;
        err = lis2dw12_read_events(lis, &ev);
        if (err == 0) {
            cli_printf(cli, "wake %s (axes 0x%x), free fall %s, %s, tap %s%s, orientation 0x%02x%s\r\n",
                       ev.wake_up ? "yes" : "no", ev.wake_axes, ev.free_fall ? "yes" : "no",
                       ev.sleep ? "still" : "moving", ev.double_tap ? "double" : ev.single_tap ? "single" : "none",
                       ev.tap_negative ? " (negative)" : "", ev.orientation, ev.orientation_change ? " (changed)" : "");
        }
    } else if (lis != NULL && argc == 2 && strcmp(argv[1], "selftest") == 0) {
        int16_t d[3];
        err = lis2dw12_self_test(lis, d);
        if (err == 0) {
            bool ok = true;
            for (int i = 0; i < 3; i++) {
                ok &= (d[i] >= 70 && d[i] <= 1500);
            }
            cli_printf(cli, "self-test x %d y %d z %d mg: %s\r\n", d[0], d[1], d[2], ok ? "pass" : "FAIL");
        }
    } else if (chip == NULL && argc == 2 && strcmp(argv[1], "stop") != 0) {
        return CLI_ERR_ARGS;
    } else if (argc == 2 && strcmp(argv[1], "id") == 0) {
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
        cli_printf(cli, "accelerometer: %s\r\n", strerror((int)-err));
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

/* --- Settings --- */

/* Secrets print as "set" with a length, never the value */
static void print_setting(cli_s *cli, const config_s *c, config_key_t key)
{
    const char *name = config_key_name(key);
    const char *v = config_get(c, key);
    if (v[0] == '\0') {
        cli_printf(cli, "%-10s (not set)\r\n", name);
    } else if (config_key_is_secret(key)) {
        cli_printf(cli, "%-10s set, %u chars\r\n", name, (unsigned)strlen(v));
    } else {
        cli_printf(cli, "%-10s %s\r\n", name, v);
    }
}

static void print_settings(cli_s *cli)
{
    config_s c;
    settings_get(&c);
    for (int k = 0; k < CONFIG_KEY_COUNT; k++) {
        print_setting(cli, &c, (config_key_t)k);
    }
    uint8_t mac[6];
    if (esp_read_mac(mac, ESP_MAC_WIFI_STA) == ESP_OK) {
        cli_printf(cli, "%-10s %02x:%02x:%02x:%02x:%02x:%02x\r\n", "mac",
                   mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    }
    cli_printf(cli, "%-10s %s, %s\r\n", "mode", mode_name(mode_get()),
               config_is_complete(&c) ? "configured" : "needs setup");
}

/* "config" lists, "config set <key> <value>" changes one (the rest of the
 * line is the value, so SSIDs with spaces work; runs of spaces collapse
 * to one), "config clear <key|all>" removes. Changes apply after a
 * restart. */
static cli_status_t cmd_config(cli_s *cli, int argc, char **argv)
{
    if (argc == 1) {
        print_settings(cli);
        return CLI_OK;
    }
    if (cli_get_level(cli) < CLI_LEVEL_DIAG) {
        cli_printf(cli, "locked: changes go through the setup page, or 'unlock'\r\n");
        return CLI_OK;
    }
    if (argc == 3 && strcmp(argv[1], "clear") == 0 && strcmp(argv[2], "all") == 0) {
        int32_t err = settings_clear_all();
        if (err == 0) {
            cli_printf(cli, "all settings cleared; reset to run setup\r\n");
        } else {
            cli_printf(cli, "clear failed: %s\r\n", strerror((int)-err));
        }
        return CLI_OK;
    }

    config_key_t key;
    if (argc < 3 || !config_key_from_name(argv[2], &key)) {
        return CLI_ERR_ARGS;
    }
    int32_t err;
    const char *why = NULL;
    if (strcmp(argv[1], "clear") == 0 && argc == 3) {
        err = settings_clear(key);
    } else if (strcmp(argv[1], "set") == 0 && argc >= 4) {
        char value[CONFIG_PASS_MAX + 2] = "";
        for (int i = 3; i < argc; i++) {
            if (i > 3) {
                strncat(value, " ", sizeof(value) - strlen(value) - 1);
            }
            strncat(value, argv[i], sizeof(value) - strlen(value) - 1);
        }
        err = settings_set(key, value, &why);
    } else {
        return CLI_ERR_ARGS;
    }

    if (err == 0) {
        cli_printf(cli, "saved; reset to use it\r\n");
    } else {
        cli_printf(cli, "not saved: %s\r\n", (why != NULL) ? why : strerror((int)-err));
    }
    return CLI_OK;
}

static cli_status_t cmd_setup(cli_s *cli, int argc, char **argv)
{
    (void)argc;
    (void)argv;
    cli_printf(cli, "restarting into setup mode (reset leaves it)\r\n");
    mode_restart_into_setup();
    return CLI_OK;                      /* not reached */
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
    log_sink_flush();
    esp_restart();
    return CLI_OK;                      /* not reached */
}

/* --- Info, partitions, core dump, factory data --- */

static const char *ota_state_name(esp_ota_img_states_t st)
{
    switch (st) {
    case ESP_OTA_IMG_NEW:            return "new";
    case ESP_OTA_IMG_PENDING_VERIFY: return "pending verify";
    case ESP_OTA_IMG_VALID:          return "valid";
    case ESP_OTA_IMG_INVALID:        return "invalid";
    case ESP_OTA_IMG_ABORTED:        return "aborted";
    default:                         return "undefined";
    }
}

static cli_status_t cmd_info(cli_s *cli, int argc, char **argv)
{
    (void)argc;
    (void)argv;
    config_s c;
    settings_get(&c);
    const char *fb = factory_board();

    cli_printf(cli, "%-10s %s\r\n", "firmware", esp_app_get_description()->version);
    cli_printf(cli, "%-10s built for %s, unit is %s%s\r\n", "board", BOARD_ID,
               (fb[0] != '\0') ? fb : "(not provisioned)",
               (fb[0] != '\0' && strcmp(fb, BOARD_ID) != 0) ? "  MISMATCH" : "");
    cli_printf(cli, "%-10s %s\r\n", "serial", c.serial);
    cli_printf(cli, "%-10s %s\r\n", "reset", crash_reset_reason());
    board_battery_s b;
    board_battery(&b);
    if (b.mv >= 0) {
        static const char *const chg[] = { "not charging", "charging", "charged" };
        cli_printf(cli, "%-10s %ld mV, %ld %%, %s, %s\r\n", "battery", (long)b.mv, (long)b.percent,
                   (b.usb == 1) ? "usb in" : "on battery", (b.charging >= 0 && b.charging <= 2) ? chg[b.charging] : "?");
    }
    if (b.board_mc != -1) {
        cli_printf(cli, "%-10s %ld.%01ld C\r\n", "board", (long)(b.board_mc / 1000), (long)(labs(b.board_mc) % 1000 / 100));
    }

    const esp_partition_t *run = esp_ota_get_running_partition();
    esp_ota_img_states_t st = ESP_OTA_IMG_UNDEFINED;
    if (run != NULL) {
        (void)esp_ota_get_state_partition(run, &st);
        cli_printf(cli, "%-10s %s at 0x%06lx, %s\r\n", "running", run->label,
                   (unsigned long)run->address, ota_state_name(st));
    }
    cli_printf(cli, "%-10s secure boot %s, flash encryption %s\r\n", "security",
               esp_secure_boot_enabled() ? "on" : "off",
               esp_efuse_is_flash_encryption_enabled() ? "on" : "off");
    cli_printf(cli, "%-10s %s\r\n", "cli", cli_level_name(cli_get_level(cli)));
    return CLI_OK;
}

static const char *part_type(const esp_partition_t *p)
{
    if (p->type == ESP_PARTITION_TYPE_APP) {
        return "app";
    }
    switch (p->subtype) {
    case ESP_PARTITION_SUBTYPE_DATA_NVS:      return "nvs";
    case ESP_PARTITION_SUBTYPE_DATA_OTA:      return "ota";
    case ESP_PARTITION_SUBTYPE_DATA_COREDUMP: return "coredump";
    default:                                  return "data";
    }
}

static cli_status_t cmd_part(cli_s *cli, int argc, char **argv)
{
    (void)argc;
    (void)argv;
    const esp_partition_t *run = esp_ota_get_running_partition();

    cli_printf(cli, "%-10s %-9s %-9s %-9s\r\n", "name", "type", "offset", "size");
    esp_partition_iterator_t it = esp_partition_find(ESP_PARTITION_TYPE_ANY,
                                                     ESP_PARTITION_SUBTYPE_ANY, NULL);
    for (; it != NULL; it = esp_partition_next(it)) {
        const esp_partition_t *p = esp_partition_get(it);
        cli_printf(cli, "%-10s %-9s 0x%06lx  %4lu KB%s%s\r\n", p->label, part_type(p),
                   (unsigned long)p->address, (unsigned long)(p->size / 1024U),
                   p->readonly ? "  read-only" : "", (p == run) ? "  running" : "");
    }
    esp_partition_iterator_release(it);
    return CLI_OK;
}

/* crash_print_summary() prints through this, one formatted piece at a time */
static void cli_print_adapter(void *ctx, const char *fmt, ...)
{
    char buf[CLI_PRINTF_MAX];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    cli_printf((cli_s *)ctx, "%s", buf);
}

/* "flash coredump" summarizes the last crash; "flash coredump erase"
 * clears it. The full dump decodes on the host: scripts/coredump.sh. */
static cli_status_t cmd_coredump(cli_s *cli, int argc, char **argv)
{
    bool erase = (argc == 2 && strcmp(argv[1], "erase") == 0);
    if (argc > 2 || (argc == 2 && !erase)) {
        return CLI_ERR_ARGS;
    }
#if CONFIG_ESP_COREDUMP_ENABLE_TO_FLASH
    if (erase) {
        esp_err_t err = esp_core_dump_image_erase();
        cli_printf(cli, "%s\r\n", (err == ESP_OK) ? "erased" : esp_err_to_name(err));
        return CLI_OK;
    }
    if (!crash_print_summary(cli_print_adapter, cli)) {
        cli_printf(cli, "no core dump (last reset: %s)\r\n", crash_reset_reason());
    }
#else
    (void)erase;
    cli_printf(cli, "core dumps are off in this build\r\n");
#endif
    return CLI_OK;
}

#if !CONFIG_MUNINK_RELEASE
/* "system crash <type>": crash on purpose to test the core dump path.
 * Dev builds only; the row isn't even compiled into a release. */
static cli_status_t cmd_crash(cli_s *cli, int argc, char **argv)
{
    if (argc == 2) {
        for (int t = 0; t < CRASH_COUNT; t++) {
            if (strcmp(argv[1], crash_type_names[t]) == 0) {
                cli_printf(cli, "crashing: %s\r\n", argv[1]);
                vTaskDelay(pdMS_TO_TICKS(100));     /* let the line go out */
                crash_now((crash_type_t)t);
            }
        }
    }
    cli_printf(cli, "types:");
    for (int t = 0; t < CRASH_COUNT; t++) {
        cli_printf(cli, " %s", crash_type_names[t]);
    }
    cli_printf(cli, "\r\n");
    return (argc == 1) ? CLI_OK : CLI_ERR_ARGS;
}
#endif

/* Secrets print as set/not set, never the value */
static cli_status_t cmd_factory(cli_s *cli, int argc, char **argv)
{
    (void)argc;
    (void)argv;
    if (!factory_present()) {
        cli_printf(cli, "not provisioned (scripts/provision.sh)\r\n");
        return CLI_OK;
    }
    const char *b = factory_board();
    cli_printf(cli, "%-10s %s\r\n", "board", (b[0] != '\0') ? b : "(not set)");
    cli_printf(cli, "%-10s %s\r\n", "api_key", (factory_api_key()[0] != '\0') ? "set" : "(not set)");
    cli_printf(cli, "%-10s %s\r\n", "setup_pw", (factory_setup_pw()[0] != '\0') ? "set" : "(not set)");
    cli_printf(cli, "%-10s %s\r\n", "cli_pw", (factory_cli_pw()[0] != '\0') ? "set" : "(not set)");
    return CLI_OK;
}

/* --- Access --- */

/* Compare without an early exit, so timing doesn't leak how much matched */
static bool same_secret(const char *a, const char *b)
{
    size_t la = strlen(a);
    size_t lb = strlen(b);
    unsigned diff = (unsigned)(la ^ lb);
    for (size_t i = 0; i < la && i < lb; i++) {
        diff |= (unsigned)(a[i] ^ b[i]);
    }
    return diff == 0;
}

/* "unlock <password>" opens diag with the unit's factory cli_pw. Dev
 * builds also take a bare "unlock" back to dev. */
static cli_status_t cmd_unlock(cli_s *cli, int argc, char **argv)
{
#if !CONFIG_MUNINK_RELEASE
    if (argc == 1) {
        cli_set_level(cli, CLI_LEVEL_DEV);
        cli_printf(cli, "dev\r\n");
        return CLI_OK;
    }
#endif
    if (argc != 2) {
        return CLI_ERR_ARGS;
    }
    const char *pw = factory_cli_pw();
    if (pw[0] == '\0' || !same_secret(argv[1], pw)) {
        vTaskDelay(pdMS_TO_TICKS(1000));    /* slow down guessing */
        cli_printf(cli, "no\r\n");
        return CLI_OK;
    }
    if (cli_get_level(cli) < CLI_LEVEL_DIAG) {
        cli_set_level(cli, CLI_LEVEL_DIAG);
    }
    cli_printf(cli, "%s\r\n", cli_level_name(cli_get_level(cli)));
    return CLI_OK;
}

static cli_status_t cmd_lock(cli_s *cli, int argc, char **argv)
{
    (void)argc;
    (void)argv;
    cli_set_level(cli, CLI_LEVEL_USER);
    cli_printf(cli, "locked\r\n");
    return CLI_OK;
}

cli_level_t cli_cmds_start_level(void)
{
#if CONFIG_MUNINK_RELEASE
    return CLI_LEVEL_USER;
#else
    /* A dev build on a unit with secure boot on still starts locked */
    return esp_secure_boot_enabled() ? CLI_LEVEL_USER : CLI_LEVEL_DEV;
#endif
}

/* --- Tables --- */

#define U CLI_LEVEL_USER
#define D CLI_LEVEL_DIAG
#define V CLI_LEVEL_DEV

/* Any order works ("?" sorts its output); kept alphabetical to read easily */
static const cli_cmd_s sys_rows[] = {
#if !CONFIG_MUNINK_RELEASE
    CLI_CMD("crash",   "system crash <type>",                    "crash on purpose (no type: list)",  cmd_crash,   V),
#endif
    CLI_CMD("heap",    "system heap",                            "heap free now and lowest",         cmd_heap,    D),
    CLI_CMD("info",    "system info",                            "firmware, board, slot, security",  cmd_info,    U),
    CLI_CMD("log",     "system log [none|error|warn|info|debug]", "show or set the log level",        cmd_log,     D),
    CLI_CMD("reset",   "system reset",                           "software reset",                   cmd_reset,   U),
    CLI_CMD("tasks",   "system tasks",                           "task state, priority, stack free", cmd_tasks,   D),
    CLI_CMD("uptime",  "system uptime",                          "time since boot",                  cmd_uptime,  U),
    CLI_CMD("version", "system version",                         "git version, IDF version, build time", cmd_version, U),
};
static const cli_table_s sys_table = CLI_TABLE(sys_rows);

static const cli_cmd_s flash_rows[] = {
    CLI_CMD("coredump", "flash coredump [erase]", "last crash summary, or clear it", cmd_coredump, D),
    CLI_CMD("factory",  "flash factory",          "factory data (secrets as set/not set)", cmd_factory, D),
    CLI_CMD("partitions", "flash partitions",     "partition table",                 cmd_part,     D),
};
static const cli_table_s flash_table = CLI_TABLE(flash_rows);

static const cli_cmd_s root_rows[] = {
    CLI_CMD("accelerometer", "accelerometer [id|status|stop|selftest|temperature|events]", "one x/y/z sample, chip info, self-test", cmd_accel, D),
    CLI_CMD("bus",      "bus [fetch]",              "next arrivals, or fetch new ones", cmd_bus,     U),
#if CONFIG_MUNINK_REVA
    CLI_CMD("charger",  "charger [on|off|current <mA>|limit <mA>|registers|ship]", "charge state, limits, faults", cmd_charger, D),
#endif
    CLI_CMD("config",   "config [set <key> <value> | clear <key|all>]", "show or change settings", cmd_config, U),
    CLI_CMD("display",  "display <bus|clear|test|splash|status>", "redraw the e-paper",       cmd_disp,     D),
    CLI_GROUP("flash",  "partitions, core dump, factory data", &flash_table, NULL,     D),
#if CONFIG_MUNINK_REVA
    CLI_CMD("gauge",    "gauge [quickstart|clear|registers]", "battery voltage, charge %, rate", cmd_gauge, D),
#endif
    CLI_CMD("log",      "log [info] | show [n] | dump | boot [n] | flush | erase", "flash log: last n lines (40), everything, one boot (the last one)", cmd_logs, D),
    CLI_CMD("led",      "led [status|auto] | <on|off|blink> [ms] | color <name|0xrrggbb|r g b> | brightness <%> | event <name> | net <state> | power <state>", "status light", cmd_led, D),
#if CONFIG_MUNINK_REVA
    CLI_CMD("button",   "button [click|press|long-press|hold-on-boot|down]", "gesture counts, or act one out", cmd_button, D),
#endif
    CLI_CMD("lock",     "lock",                     "back to the user level",          cmd_lock,     D),
    CLI_CMD("setup",    "setup",                    "restart into Wi-Fi setup mode",   cmd_setup,    U),
    CLI_CMD("shutdown", "shutdown",                 "off until shaken, shows an off screen", cmd_shutdown, U),
    CLI_CMD("sleep",    "sleep",                    "deep sleep until motion",         cmd_sleep,    D),
    CLI_GROUP("system", "system info and control", &sys_table, NULL,                   U),
#if CONFIG_MUNINK_REVA
    CLI_CMD("temperature", "temperature",           "board temperature and charge zone", cmd_temperature, D),
#endif
    CLI_CMD("unlock",   "unlock <password>",        "open diagnostics",                cmd_unlock,   U),
    CLI_CMD("wifi",     "wifi",                     "link state, ip, rssi",            cmd_wifi,     U),
};

#undef U
#undef D
#undef V

const cli_table_s cli_root = CLI_TABLE(root_rows);
