/*
 * task_transit.h
 *
 * Transit task: on request, fetches StopMonitoring from 511.org over
 * HTTPS, inflates it (lib/gzip), parses it (lib/transit), and keeps the
 * latest arrivals for anyone who asks.
 *
 * Notes:
 * - transit_request_fetch() never blocks. The fetch happens in this task.
 * - transit_get() copies the latest result under a mutex. Check
 *   valid before using it.
 * - Big stack: tinfl keeps ~11 KB on the stack while inflating.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#ifndef TASK_TRANSIT_H
#define TASK_TRANSIT_H

#include <stdbool.h>
#include <stdint.h>
#include "transit.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    bool               valid;       /* at least one good fetch */
    int                last_err;    /* 0 = last fetch OK */
    uint32_t           attempts;    /* fetches finished, good or bad */
    uint32_t           fetched_ms;  /* uptime of the last good fetch */
    transit_arrivals_s arrivals;
} transit_result_s;

void task_transit(void *arg);

/* Ask for a fetch. Returns false if one is already pending. */
bool transit_request_fetch(void);

/* Copy of the latest result */
void transit_get(transit_result_s *out);

#ifdef __cplusplus
}
#endif

#endif /* TASK_TRANSIT_H */
