/*
 * transit.c
 *
 * StopMonitoring parser. See transit.h for the shape.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#include "transit.h"

#include <stdio.h>
#include <stdint.h>
#include <string.h>

#include "cJSON.h"

/* yoinked from https://howardhinnant.github.io/date_algorithms.html */
static int64_t days_from_civil(int64_t y, unsigned m, unsigned d)
{
    y -= m <= 2;
    const int64_t era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = (unsigned)(y - era * 400);       // [0, 399]
    const unsigned doy = (153 * (m > 2 ? m - 3 : m + 9) + 2) / 5 + d - 1; // [0, 365]
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy; // [0, 146096]
    return era * 146097 + (int64_t)doe - 719468;
}

/* Skip a UTF-8 BOM (EF BB BF) if present */
static const char *skip_bom(const char *s, size_t *len)
{
    if (*len >= 3 && (uint8_t)s[0] == 0xEF && (uint8_t)s[1] == 0xBB && (uint8_t)s[2] == 0xBF) {
        *len -= 3;
        return s + 3;
    }
    return s;
}

bool transit_parse_time(const char *iso_time, int64_t *out_utc)
{
    int y, mo, d, h, mi, s;
    if (sscanf(iso_time, "%4d-%2d-%2dT%2d:%2d:%2dZ", &y, &mo, &d, &h, &mi, &s) != 6) {
        return false;
    }
    if (mo < 1 || mo > 12 || d < 1 || d > 31 || h > 23 || mi > 59 || s > 60) {
        return false;
    }

    int64_t days = days_from_civil(y, (unsigned)mo, (unsigned)d);
    *out_utc = days * 86400 + h * 3600 + mi * 60 + s;
    return true;
}

int transit_minutes_until(const transit_arrivals_s *transit_arrivals, uint8_t i)
{
    if (i >= transit_arrivals->count) {
        return 0;
    }
    int64_t secs = transit_arrivals->arrivals[i].arrive_utc - transit_arrivals->now_utc;
    return (secs > 0) ? (int)(secs / 60) : 0;
}

transit_status_t transit_parse(const char *json, size_t len, transit_arrivals_s *out)
{
    memset(out, 0, sizeof(*out));
    json = skip_bom(json, &len);

    cJSON *root = cJSON_ParseWithLength(json, len);
    if (root == NULL) {
        return TRANSIT_ERR_JSON;
    }

    transit_status_t rc = TRANSIT_ERR_SHAPE;

    /* Open the "ServiceDelivery" level */
    const cJSON *sd = cJSON_GetObjectItemCaseSensitive(root, "ServiceDelivery");

    /* Inside it, find "ResponseTimestamp" */
    const cJSON *timestamp = cJSON_GetObjectItemCaseSensitive(sd, "ResponseTimestamp");

    /* It should be a string like "2026-11-30T23:54:00Z" */
    if (cJSON_IsString(timestamp)) {
        transit_parse_time(timestamp->valuestring, &out->now_utc);
    }
    const cJSON *smd    = cJSON_GetObjectItemCaseSensitive(sd, "StopMonitoringDelivery");
    const cJSON *visits = cJSON_GetObjectItemCaseSensitive(smd, "MonitoredStopVisit");

    if (cJSON_IsArray(visits)) {
        rc = TRANSIT_OK;        /* found the list; empty is still OK */
    }

    const cJSON *visit;
    cJSON_ArrayForEach(visit, visits) {
        if (out->count == TRANSIT_MAX_ARRIVALS) {
            break;                          /* display only needs a few */
        }

        /* Same move as before: open one level at a time */
        const cJSON *j    = cJSON_GetObjectItemCaseSensitive(visit, "MonitoredVehicleJourney");
        const cJSON *line = cJSON_GetObjectItemCaseSensitive(j, "LineRef");
        const cJSON *dest = cJSON_GetObjectItemCaseSensitive(j, "DestinationName");
        const cJSON *call = cJSON_GetObjectItemCaseSensitive(j, "MonitoredCall");
        const cJSON *eta  = cJSON_GetObjectItemCaseSensitive(call, "ExpectedArrivalTime");

        /* Missing anything? Skip this bus, keep the rest */
        if (!cJSON_IsString(line) || !cJSON_IsString(dest) || !cJSON_IsString(eta)) {
            continue;
        }

        transit_arrival_s *transit_arrival = &out->arrivals[out->count];
        if (!transit_parse_time(eta->valuestring, &transit_arrival->arrive_utc)) {
            continue;
        }
        snprintf(transit_arrival->line, sizeof(transit_arrival->line), "%s", line->valuestring);
        snprintf(transit_arrival->dest, sizeof(transit_arrival->dest), "%s", dest->valuestring);
        out->count++;
    }

    cJSON_Delete(root);
    return rc;
}
