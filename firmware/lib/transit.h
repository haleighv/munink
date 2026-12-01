/*
 * transit.h
 *
 * Parse a 511.org StopMonitoring JSON response into a short list of
 * arrivals. Portable (no HAL, no RTOS), uses cJSON.
 *
 * Response shape (only what we read):
 *   ServiceDelivery
 *     ResponseTimestamp                     "2026-11-30T23:54:00Z"
 *     StopMonitoringDelivery
 *       MonitoredStopVisit[]
 *         MonitoredVehicleJourney
 *           LineRef                         "31"
 *           DestinationName                 "Cyril Magnin St & Market St"
 *           MonitoredCall
 *             ExpectedArrivalTime           "2026-12-01T00:03:12Z"
 *
 * Notes:
 * - Times are UTC. Use ResponseTimestamp as "now", so the device doesn't
 *   need SNTP just to show minutes.
 * - Skips a leading UTF-8 BOM if there is one.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#ifndef TRANSIT_H
#define TRANSIT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define TRANSIT_MAX_ARRIVALS    4       /* the display shows a few at most */
#define TRANSIT_LINE_MAX        8       /* "31", "5R", "N" */
#define TRANSIT_DEST_MAX        48

typedef enum {
    TRANSIT_OK          =  0,
    TRANSIT_ERR_JSON    = -1,   /* not JSON */
    TRANSIT_ERR_SHAPE   = -2,   /* JSON, but not the fields we expect */
    TRANSIT_ERR_TIME    = -3    /* a timestamp didn't parse */
} transit_status_t;

typedef struct {
    char    line[TRANSIT_LINE_MAX];
    char    dest[TRANSIT_DEST_MAX];
    int64_t arrive_utc;         /* seconds since 1970 */
} transit_arrival_s;

typedef struct {
    int64_t           now_utc;  /* ResponseTimestamp */
    uint8_t           count;
    transit_arrival_s arrivals[TRANSIT_MAX_ARRIVALS];
} transit_arrivals_s;

/* Parse json (len bytes, needn't be NUL-terminated). Keeps the first
 * TRANSIT_MAX_ARRIVALS visits, in response order. */
transit_status_t transit_parse(const char *json, size_t len, transit_arrivals_s *out);

/* "2026-12-01T00:03:12Z" -> seconds since 1970. UTC only ("Z"). */
bool transit_parse_time(const char *iso, int64_t *out_utc);

/* Whole minutes from now_utc to arrival i, rounded down, never negative */
int transit_minutes_until(const transit_arrivals_s *a, uint8_t i);

#ifdef __cplusplus
}
#endif

#endif /* TRANSIT_H */
