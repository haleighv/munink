/*
 * task_led.c
 *
 * LED task, see task_led.h. Waits on its command queue; while a pattern
 * moves (breathing, fading, blinks) it wakes when the next frame is due,
 * otherwise only when something changes.
 *
 * Rev A: the headlights, at 30 % brightness to start. Prototype: the XIAO
 * user LED on IO15, active low.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#define LOG_TAG "led"
#include "task_led.h"
#include "board.h"
#include "log.h"
#include "task_utilities.h"

#include <strings.h>    /* strcasecmp */

#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

#define LED_PIN             GPIO_NUM_15
#define LED_ON_LEVEL        0           /* XIAO ESP32C6 user LED is active low */
#define LED_QUEUE_DEPTH     8
#define START_BRIGHTNESS    30

typedef enum { CMD_MODE, CMD_COLOR, CMD_BRIGHTNESS, CMD_NET, CMD_POWER, CMD_EVENT, CMD_AUTO } led_cmd_kind_t;

typedef struct {
    led_cmd_kind_t kind;
    union {
        struct { led_mode_t mode; uint16_t period_ms; } m;
        headlight_rgb_s color;
        uint8_t         brightness;
        led_net_t       net;
        led_power_t     power;
        led_event_t     event;
    } u;
} led_cmd_s;

static headlight_s      *headlight;        /* NULL on the prototype */
static QueueHandle_t     cmd_queue;
static led_pattern_s     pattern;
static bool              manual;
static led_mode_t        manual_mode = LED_MODE_ON;
static uint16_t          manual_period = LED_BLINK_DEFAULT_MS;
static uint32_t          manual_since;
static headlight_rgb_s   manual_color = HEADLIGHT_WHITE;
static led_rgb_s         shown;
static bool              shown_valid;      /* false: next write always goes out */
static led_status_s      status_copy;      /* for led_get_status() from other tasks */
static SemaphoreHandle_t status_lock;

static const char *const mode_names[LED_MODE_COUNT] = { "off", "on", "blink" };
static const char *const net_names[] = { "none", "connecting", "connected", "setup" };
static const char *const power_names[] = { "battery", "charging", "full" };

static uint32_t uptime_ms(void)
{
    return (uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS);
}

static void write_rgb(led_rgb_s c)
{
    if (shown_valid && c.r == shown.r && c.g == shown.g && c.b == shown.b) {
        return;
    }
    shown = c;
    shown_valid = true;
    if (headlight != NULL) {
        (void)headlight_set_rgb(headlight, c.r, c.g, c.b);
        return;
    }
    bool on = c.r >= 128 || c.g >= 128 || c.b >= 128;
    gpio_set_level(LED_PIN, on ? LED_ON_LEVEL : !LED_ON_LEVEL);
}

/* --- Public --- */

static bool send(const led_cmd_s *cmd)
{
    return cmd_queue != NULL && xQueueSend(cmd_queue, cmd, 0) == pdPASS;
}

bool led_set_net(led_net_t net)
{
    led_cmd_s cmd = { .kind = CMD_NET, .u.net = net };
    return send(&cmd);
}

bool led_set_power(led_power_t power)
{
    led_cmd_s cmd = { .kind = CMD_POWER, .u.power = power };
    return send(&cmd);
}

bool led_event(led_event_t ev)
{
    led_cmd_s cmd = { .kind = CMD_EVENT, .u.event = ev };
    return send(&cmd);
}

bool led_set(led_mode_t mode, uint16_t period_ms)
{
    if (mode >= LED_MODE_COUNT) {
        return false;
    }
    led_cmd_s cmd = { .kind = CMD_MODE, .u.m = { mode, period_ms } };
    return send(&cmd);
}

bool led_set_color(headlight_rgb_s c)
{
    led_cmd_s cmd = { .kind = CMD_COLOR, .u.color = c };
    return send(&cmd);
}

bool led_set_brightness(uint8_t percent)
{
    led_cmd_s cmd = { .kind = CMD_BRIGHTNESS, .u.brightness = percent };
    return percent <= 100 && send(&cmd);
}

bool led_auto(void)
{
    led_cmd_s cmd = { .kind = CMD_AUTO };
    return send(&cmd);
}

bool led_has_color(void)
{
    return board_headlight() != NULL;
}

void led_get_status(led_status_s *out)
{
    if (status_lock == NULL) {
        *out = (led_status_s){ 0 };
        return;
    }
    xSemaphoreTake(status_lock, portMAX_DELAY);
    *out = status_copy;
    xSemaphoreGive(status_lock);
}

const char *led_mode_name(led_mode_t mode)
{
    return (mode < LED_MODE_COUNT) ? mode_names[mode] : "?";
}

bool led_mode_from_str(const char *s, led_mode_t *out)
{
    for (int i = 0; i < LED_MODE_COUNT; i++) {
        if (strcasecmp(s, mode_names[i]) == 0) {
            *out = (led_mode_t)i;
            return true;
        }
    }
    return false;
}

const char *led_net_name(led_net_t net)
{
    return (net <= LED_NET_SETUP) ? net_names[net] : "?";
}

const char *led_power_name(led_power_t power)
{
    return (power <= LED_POWER_FULL) ? power_names[power] : "?";
}

/* --- Task --- */

static void apply(const led_cmd_s *cmd, uint32_t now)
{
    switch (cmd->kind) {
    case CMD_MODE:
        manual = true;
        manual_mode = cmd->u.m.mode;
        manual_period = (cmd->u.m.period_ms >= 2) ? cmd->u.m.period_ms : LED_BLINK_DEFAULT_MS;
        manual_since = now;
        break;
    case CMD_COLOR:
        manual = true;
        manual_color = cmd->u.color;
        if (manual_mode == LED_MODE_OFF) {
            manual_mode = LED_MODE_ON;      /* picking a color means show it */
        }
        break;
    case CMD_BRIGHTNESS:
        if (headlight != NULL) {
            (void)headlight_set_brightness(headlight, cmd->u.brightness);
            shown_valid = false;            /* rewrite at the new brightness */
        }
        break;
    case CMD_NET:
        pattern.net = cmd->u.net;
        break;
    case CMD_POWER:
        pattern.power = cmd->u.power;
        break;
    case CMD_EVENT:
        (void)led_pattern_event(&pattern, cmd->u.event, now);
        break;
    case CMD_AUTO:
        manual = false;
        break;
    }
}

/* Draw the current frame; returns ms until the next one is due (0: none) */
static uint32_t render(uint32_t now)
{
    uint32_t next = 0;
    if (manual) {
        led_rgb_s c = { manual_color.r, manual_color.g, manual_color.b };
        if (manual_mode == LED_MODE_OFF) {
            c = LED_RGB_OFF;
        } else if (manual_mode == LED_MODE_BLINK) {
            uint32_t half = manual_period / 2;
            uint32_t ph = (now - manual_since) % manual_period;
            if (ph >= half) {
                c = LED_RGB_OFF;
            }
            next = (ph < half) ? half - ph : manual_period - ph;
        }
        write_rgb(c);
    } else {
        write_rgb(led_pattern_render(&pattern, now, &next));
    }

    xSemaphoreTake(status_lock, portMAX_DELAY);
    status_copy = (led_status_s){ manual, manual_mode, pattern.net, pattern.power, pattern.event };
    xSemaphoreGive(status_lock);
    return next;
}

static void initialize(void)
{
    headlight = board_headlight();
    if (headlight != NULL) {
        (void)headlight_set_brightness(headlight, START_BRIGHTNESS);
    } else {
#if !CONFIG_MUNINK_REVA
        gpio_reset_pin(LED_PIN);
        gpio_set_direction(LED_PIN, GPIO_MODE_OUTPUT);
#endif
    }
    led_pattern_init(&pattern);
    status_lock = xSemaphoreCreateMutex();
    configASSERT(status_lock != NULL);
    cmd_queue = xQueueCreate(LED_QUEUE_DEPTH, sizeof(led_cmd_s));
    configASSERT(cmd_queue != NULL);
    write_rgb(LED_RGB_OFF);
}

void task_led(void *arg)
{
    (void)arg;

    initialize();
    task_sync();

    uint32_t next = render(uptime_ms());
    for (;;) {
        TickType_t wait = portMAX_DELAY;
        if (next != 0) {
            wait = pdMS_TO_TICKS(next);
            if (wait == 0) {
                wait = 1;
            }
        }
        led_cmd_s cmd;
        if (xQueueReceive(cmd_queue, &cmd, wait) == pdPASS) {
            uint32_t now = uptime_ms();
            apply(&cmd, now);
            while (xQueueReceive(cmd_queue, &cmd, 0) == pdPASS) {
                apply(&cmd, now);
            }
        }
        next = render(uptime_ms());
    }
}
