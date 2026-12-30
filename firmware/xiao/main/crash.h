/*
 * crash.h
 *
 * Crash reporting: why the chip last reset, a summary of the core dump
 * in flash, and (dev builds only) ways to crash on purpose to test it.
 *
 * Notes:
 * - The panic handler writes the core dump; nothing here runs at crash
 *   time. This module only reads the dump back after the reboot.
 * - The full dump decodes on the host: scripts/coredump.sh.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#ifndef CRASH_H
#define CRASH_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Why the chip last reset, as a short word ("power-on", "panic", ...) */
const char *crash_reset_reason(void);

/* True if the last reset was a crash (panic or watchdog) */
bool crash_last_reset_was_crash(void);

/* Log a one-line warning at boot if the last reset was a crash */
void crash_log_boot(void);

typedef void (*crash_print_fn)(void *ctx, const char *fmt, ...);

/* Print the core dump summary through print(). Returns false if there's
 * no core dump in flash. */
bool crash_print_summary(crash_print_fn print, void *ctx);

/* Ways to crash on purpose; names for the CLI and help */
typedef enum {
    CRASH_ABORT,        /* abort() */
    CRASH_ASSERT,       /* a failed assert() */
    CRASH_LOAD,         /* read from address 0: load access fault */
    CRASH_STORE,        /* write to address 0: store access fault */
    CRASH_ILLEGAL,      /* illegal instruction */
    CRASH_STACK,        /* runaway recursion: stack overflow */
    CRASH_HANG,         /* busy loop: task watchdog after 5 s */
    CRASH_INTWDT,       /* interrupts off: interrupt watchdog after 300 ms */
    CRASH_COUNT
} crash_type_t;

extern const char *const crash_type_names[CRASH_COUNT];

/* Crash now. Doesn't return. */
void crash_now(crash_type_t type);

#endif /* CRASH_H */
