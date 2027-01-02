/*
 * log_sink.h
 *
 * Where log lines go besides the serial port:
 *
 * - Timestamps: once the clock is set (clock.h, from the 511 server's
 *   time), console lines show local time and uptime:
 *       I (21:42:07.123 8477) wifi: got ip 192.168.4.33
 *   Before that they're as ESP-IDF prints them: I (8477) wifi: ...
 * - Flash log: every line also goes to a 4 KB ring in RTC memory, which
 *   survives deep sleep and a crash reset, and from there to the "log"
 *   partition (lib/flashlog.h): when the ring is half full, every 30 s,
 *   before sleep, restart or ship mode, and on the boot after a crash
 *   (what was still in RAM when it went down).
 *
 * Read it back with the "log" CLI command, or off the chip with
 * scripts/logs.sh. Lines from ROM and the bootloader don't go through
 * here.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2027 haleighv
 * SPDX-License-Identifier: MIT
 */
#ifndef LOG_SINK_H
#define LOG_SINK_H

#include <stdbool.h>
#include <stdint.h>
#include "flashlog.h"

#ifdef __cplusplus
extern "C" {
#endif

#define LOG_SINK_FLUSH_S    30

/* First thing in app_main (after clock_init): opens the flash log, saves
 * any lines kept in RAM from before a reset, and hooks ESP-IDF's log
 * output. */
void log_sink_init(void);

/* Write what's in RAM to flash now. Call before deep sleep, restart or
 * power off. Safe from any task; does nothing before init. */
void log_sink_flush(void);

/* The flusher task (both task tables) */
void task_logs(void *arg);

/* For the CLI. Each takes the flash log's lock. */
bool    log_sink_ready(void);           /* false: no "log" partition */
int32_t log_sink_walk(flashlog_cb_t cb, void *arg);
int32_t log_sink_stats(flashlog_stats_s *out);
int32_t log_sink_erase(void);
uint16_t log_sink_boot(void);           /* this start's boot number */

typedef struct {
    uint32_t staged_bytes;      /* in RAM, not yet in flash */
    uint32_t dropped;           /* lines lost because RAM was full */
    uint32_t kept_from_reset;   /* lines saved at boot from before the reset */
    uint32_t partition_bytes;
} log_sink_info_s;
void log_sink_info(log_sink_info_s *out);

#ifdef __cplusplus
}
#endif

#endif /* LOG_SINK_H */
