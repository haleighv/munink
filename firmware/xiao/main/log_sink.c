/*
 * log_sink.c
 *
 * See log_sink.h.
 *
 * Path of a line: ESP_LOGx -> esp_log_set_vprintf hook (this file) ->
 * formatted once into a buffer -> console (with the wall time added) and
 * the RTC staging ring -> task_logs -> lib/flashlog on the "log"
 * partition.
 *
 * The staging ring lives in RTC memory that isn't cleared on reset
 * (RTC_NOINIT), so after a panic or watchdog reset the last lines before
 * it are still there; log_sink_init() writes them to flash with the boot
 * number they were logged under. A power loss clears it: the magic and
 * bounds checks catch the garbage.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2027 haleighv
 * SPDX-License-Identifier: MIT
 */
#include "log_sink.h"
#include "clock.h"
#include "task_utilities.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <time.h>

#include "esp_attr.h"
#include "esp_log.h"
#include "esp_partition.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

#define PARTITION_SUBTYPE   0x40        /* partitions.csv: log, data, 0x40 */
#define STAGE_BYTES         4096
#define STAGE_MAGIC         0x4C4F4753u /* "SGOL" */
#define LOG_LINE_BYTES            256

/* Staged entry: header, then text */
typedef struct __attribute__((packed)) {
    uint16_t len;           /* whole entry */
    uint16_t boot;
    char     level;
    uint8_t  pad;
    uint32_t uptime_ms;
    int64_t  utc_ms;
} stage_hdr_s;

typedef struct {
    uint32_t magic;
    uint32_t head, tail, used;      /* bytes */
    uint32_t dropped;
    uint8_t  buf[STAGE_BYTES];
} stage_s;

static RTC_NOINIT_ATTR stage_s stage;
static portMUX_TYPE stage_mux = portMUX_INITIALIZER_UNLOCKED;

static const esp_partition_t *part;
static flashlog_s        flog;
static bool              flog_ok;
static SemaphoreHandle_t flash_lock;
static SemaphoreHandle_t line_lock;
static char              line[LOG_LINE_BYTES];
static vprintf_like_t    orig_vprintf;
static TaskHandle_t      flusher;
static uint32_t          kept_from_reset;

/* --- Partition access for flashlog --- */

static int32_t p_read(void *ctx, uint32_t off, void *buf, size_t len)
{
    (void)ctx;
    return esp_partition_read(part, off, buf, len) == ESP_OK ? 0 : -5;
}

static int32_t p_write(void *ctx, uint32_t off, const void *buf, size_t len)
{
    (void)ctx;
    return esp_partition_write(part, off, buf, len) == ESP_OK ? 0 : -5;
}

static int32_t p_erase(void *ctx, uint32_t off)
{
    (void)ctx;
    return esp_partition_erase_range(part, off, FLASHLOG_SECTOR) == ESP_OK ? 0 : -5;
}

/* --- Staging ring (RTC memory) --- */

static bool stage_sane(void)
{
    return stage.magic == STAGE_MAGIC && stage.head < STAGE_BYTES && stage.tail < STAGE_BYTES &&
           stage.used <= STAGE_BYTES && ((stage.tail + stage.used) % STAGE_BYTES) == stage.head;
}

static void stage_reset(void)
{
    stage.head = stage.tail = stage.used = 0;
    stage.dropped = 0;
    stage.magic = STAGE_MAGIC;
}

static void ring_put(const void *src, uint32_t n)
{
    const uint8_t *p = src;
    uint32_t first = STAGE_BYTES - stage.head;
    if (first > n) {
        first = n;
    }
    memcpy(stage.buf + stage.head, p, first);
    memcpy(stage.buf, p + first, n - first);
    stage.head = (stage.head + n) % STAGE_BYTES;
    stage.used += n;
}

static void ring_get(void *dst, uint32_t at, uint32_t n)
{
    uint8_t *p = dst;
    uint32_t first = STAGE_BYTES - at;
    if (first > n) {
        first = n;
    }
    memcpy(p, stage.buf + at, first);
    memcpy(p + first, stage.buf, n - first);
}

/* Returns true if it's now past half full (time to flush) */
static bool stage_push(char level, uint32_t uptime_ms, int64_t utc_ms, const char *text, uint32_t len)
{
    if (len > FLASHLOG_TEXT_MAX) {
        len = FLASHLOG_TEXT_MAX;
    }
    stage_hdr_s h = { (uint16_t)(sizeof(h) + len), flog.boot, level, 0, uptime_ms, utc_ms };
    bool half;
    portENTER_CRITICAL(&stage_mux);
    if (STAGE_BYTES - stage.used < h.len) {
        stage.dropped++;
    } else {
        ring_put(&h, sizeof(h));
        ring_put(text, len);
    }
    half = stage.used > STAGE_BYTES / 2;
    portEXIT_CRITICAL(&stage_mux);
    return half;
}

/* Take the oldest entry; false if empty (or the ring was bad: reset) */
static bool stage_pop(stage_hdr_s *h, char *text)
{
    bool ok = false;
    portENTER_CRITICAL(&stage_mux);
    if (stage.used >= sizeof(*h)) {
        ring_get(h, stage.tail, sizeof(*h));
        uint32_t tlen = (uint32_t)h->len - sizeof(*h);
        if (h->len < sizeof(*h) || tlen > FLASHLOG_TEXT_MAX || h->len > stage.used) {
            stage_reset();      /* garbage: drop it all */
        } else {
            ring_get(text, (stage.tail + sizeof(*h)) % STAGE_BYTES, tlen);
            text[tlen] = '\0';
            stage.tail = (stage.tail + h->len) % STAGE_BYTES;
            stage.used -= h->len;
            ok = true;
        }
    }
    portEXIT_CRITICAL(&stage_mux);
    return ok;
}

/* --- Hook --- */

static int out(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int n = orig_vprintf(fmt, ap);
    va_end(ap);
    return n;
}

static int64_t now_utc_ms(void)
{
    if (!clock_valid()) {
        return 0;
    }
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return (int64_t)tv.tv_sec * 1000 + tv.tv_usec / 1000;
}

/* One whole line (no newline): to the RAM ring, and to the console with
 * the wall time. ESP-IDF v1 lines look like "I (8477) tag: message". */
static bool emit_line(char *ln)
{
    size_t len = strlen(ln);
    while (len > 0 && (ln[len - 1] == '\r' || ln[len - 1] == '\n')) {
        ln[--len] = '\0';
    }

    char level = '?';
    uint32_t up = (uint32_t)(esp_timer_get_time() / 1000);
    const char *text = ln;
    if (len > 4 && strchr("EWIDV", ln[0]) != NULL && ln[1] == ' ' && ln[2] == '(') {
        char *end;
        unsigned long v = strtoul(ln + 3, &end, 10);
        if (*end == ')' && end[1] == ' ') {
            level = ln[0];
            up = (uint32_t)v;
            text = end + 2;
        }
    }
    int64_t utc = now_utc_ms();
    bool half = stage_push(level, up, utc, text, (uint32_t)strlen(text));

    if (utc != 0 && level != '?') {
        time_t t = (time_t)(utc / 1000);
        struct tm lt;
        localtime_r(&t, &lt);
        out("%c (%02d:%02d:%02d.%03d %lu) %s\n", level, lt.tm_hour, lt.tm_min, lt.tm_sec,
            (int)(utc % 1000), (unsigned long)up, text);
    } else {
        out("%s\n", ln);
    }
    return half;
}

/* Some callers (the Wi-Fi library) print a line in pieces: the "I (…)
 * wifi:" prefix, the message, then the newline, each its own vprintf.
 * Pieces collect in pend until a newline ends the line. A piece from
 * another task ends whatever was pending first, so two tasks' lines
 * never merge. */
static char         pend[LOG_LINE_BYTES];
static size_t       pend_len;
static TaskHandle_t pend_task;

static int hook(const char *fmt, va_list ap)
{
    if (xPortInIsrContext() || xTaskGetSchedulerState() != taskSCHEDULER_RUNNING || line_lock == NULL ||
        xSemaphoreTake(line_lock, pdMS_TO_TICKS(100)) != pdTRUE) {
        return orig_vprintf(fmt, ap);
    }
    int n = vsnprintf(line, sizeof(line), fmt, ap);
    TaskHandle_t me = xTaskGetCurrentTaskHandle();
    bool half = false;

    if (pend_len > 0 && pend_task != me) {
        pend[pend_len] = '\0';
        half |= emit_line(pend);
        pend_len = 0;
    }
    pend_task = me;

    /* Append, emitting at each newline (or when the buffer is full) */
    for (const char *c = line; *c != '\0'; c++) {
        if (*c == '\n' || pend_len >= sizeof(pend) - 1) {
            pend[pend_len] = '\0';
            if (pend_len > 0) {
                half |= emit_line(pend);
            }
            pend_len = 0;
            if (*c == '\n') {
                continue;
            }
        }
        pend[pend_len++] = *c;
    }
    xSemaphoreGive(line_lock);

    if (half && flusher != NULL && me != flusher) {
        xTaskNotifyGive(flusher);
    }
    return n;
}

/* --- Public --- */

void log_sink_flush(void)
{
    if (!flog_ok || flash_lock == NULL) {
        return;
    }
    xSemaphoreTake(flash_lock, portMAX_DELAY);
    stage_hdr_s h;
    char text[FLASHLOG_TEXT_MAX + 1];
    uint32_t dropped;
    portENTER_CRITICAL(&stage_mux);
    dropped = stage.dropped;
    stage.dropped = 0;
    portEXIT_CRITICAL(&stage_mux);
    while (stage_pop(&h, text)) {
        (void)flashlog_append_boot(&flog, h.boot, h.level, h.uptime_ms, h.utc_ms, text, strlen(text));
    }
    if (dropped > 0) {
        char msg[48];
        int m = snprintf(msg, sizeof(msg), "log: %lu lines lost (RAM full)", (unsigned long)dropped);
        (void)flashlog_append(&flog, 'W', (uint32_t)(esp_timer_get_time() / 1000), now_utc_ms(), msg, (size_t)m);
    }
    xSemaphoreGive(flash_lock);
}

void log_sink_init(void)
{
    flash_lock = xSemaphoreCreateMutex();
    line_lock = xSemaphoreCreateMutex();

    bool kept = stage_sane() && stage.used > 0;
    if (!stage_sane()) {
        stage_reset();
    }

    part = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, PARTITION_SUBTYPE, "log");
    if (part != NULL && part->size >= 2 * FLASHLOG_SECTOR) {
        flashlog_io_s io = { p_read, p_write, p_erase, NULL, (uint32_t)(part->size / FLASHLOG_SECTOR * FLASHLOG_SECTOR) };
        flog_ok = (flashlog_init(&flog, &io) == 0);
    }

    if (kept && flog_ok) {
        kept_from_reset = 0;
        stage_hdr_s h;
        char text[FLASHLOG_TEXT_MAX + 1];
        xSemaphoreTake(flash_lock, portMAX_DELAY);
        while (stage_pop(&h, text)) {
            (void)flashlog_append_boot(&flog, h.boot, h.level, h.uptime_ms, h.utc_ms, text, strlen(text));
            kept_from_reset++;
        }
        xSemaphoreGive(flash_lock);
    } else {
        stage_reset();      /* a cold start: whatever's there is noise */
    }

    orig_vprintf = esp_log_set_vprintf(hook);

    if (!flog_ok) {
        ESP_LOGW("log", "no log partition: lines go to the console only");
    } else {
        ESP_LOGI("log", "boot %u", flog.boot);
        if (kept_from_reset) {
            ESP_LOGI("log", "saved %lu lines from before the reset", (unsigned long)kept_from_reset);
        }
    }
}

void task_logs(void *arg)
{
    (void)arg;
    flusher = xTaskGetCurrentTaskHandle();
    task_sync();
    for (;;) {
        (void)ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(LOG_SINK_FLUSH_S * 1000));
        log_sink_flush();
    }
}

bool log_sink_ready(void)
{
    return flog_ok;
}

int32_t log_sink_walk(flashlog_cb_t cb, void *arg)
{
    if (!flog_ok) {
        return -19;
    }
    log_sink_flush();       /* so the newest lines are in it */
    xSemaphoreTake(flash_lock, portMAX_DELAY);
    int32_t n = flashlog_walk(&flog, cb, arg);
    xSemaphoreGive(flash_lock);
    return n;
}

int32_t log_sink_stats(flashlog_stats_s *out_stats)
{
    if (!flog_ok) {
        return -19;
    }
    xSemaphoreTake(flash_lock, portMAX_DELAY);
    int32_t rc = flashlog_stats(&flog, out_stats);
    xSemaphoreGive(flash_lock);
    return rc;
}

int32_t log_sink_erase(void)
{
    if (!flog_ok) {
        return -19;
    }
    xSemaphoreTake(flash_lock, portMAX_DELAY);
    portENTER_CRITICAL(&stage_mux);
    stage_reset();
    portEXIT_CRITICAL(&stage_mux);
    int32_t rc = flashlog_erase(&flog);
    xSemaphoreGive(flash_lock);
    return rc;
}

uint16_t log_sink_boot(void)
{
    return flog.boot;
}

void log_sink_info(log_sink_info_s *o)
{
    portENTER_CRITICAL(&stage_mux);
    o->staged_bytes = stage.used;
    o->dropped = stage.dropped;
    portEXIT_CRITICAL(&stage_mux);
    o->kept_from_reset = kept_from_reset;
    o->partition_bytes = part ? (uint32_t)part->size : 0;
}
