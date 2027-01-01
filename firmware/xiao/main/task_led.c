/*
 * task_led.c
 *
 * LED task. Waits on its command queue and drives the status light: the
 * XIAO user LED on the prototype, the RGB headlights on rev A (in the
 * color and brightness last set, green at 30 % to start):
 * - on/off: pin written right away
 * - blink:  auto-reload software timer, toggles every period/2
 *
 * The timer callback runs in the FreeRTOS timer task, not here. It can
 * still fire once after the mode changed (an expiry that was already
 * due), so it checks the current mode first and does nothing if the LED
 * isn't blinking anymore.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#define LOG_TAG "led"
#include "task_led.h"
#include "log.h"
#include "task_utilities.h"
#include "board.h"

#include <strings.h>    /* strcasecmp */

#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "freertos/timers.h"
#include "driver/gpio.h"

#define LED_PIN         GPIO_NUM_15
#define LED_ON_LEVEL    0           /* XIAO ESP32C6 user LED is active low */
#define LED_QUEUE_DEPTH 4

#define HEADLIGHT_START_COLOR       HEADLIGHT_GREEN
#define HEADLIGHT_START_BRIGHTNESS  30

typedef enum { CMD_MODE, CMD_COLOR, CMD_BRIGHTNESS } led_cmd_kind_t;

typedef struct {
    led_cmd_kind_t  kind;
    led_mode_t      mode;
    uint16_t        period_ms;
    headlight_rgb_s color;
    uint8_t         brightness;
} led_cmd_s;

static headlight_s     *headlight;          /* NULL on the prototype */
static headlight_rgb_s  color = HEADLIGHT_START_COLOR;

static QueueHandle_t       cmd_queue;
static TimerHandle_t       blink_timer;
static volatile led_mode_t cur_mode;
static bool                lit;         /* timer task only, while blinking */

static const char *const mode_names[LED_MODE_COUNT] = { "off", "on", "blink" };

static void write_pin(bool on)
{
    if (headlight != NULL) {
        (void)headlight_set_color(headlight, on ? color : HEADLIGHT_OFF);
        return;
    }
    gpio_set_level(LED_PIN, on ? LED_ON_LEVEL : !LED_ON_LEVEL);
}

/* --- Public --- */

bool led_set(led_mode_t mode, uint16_t period_ms)
{
    if (mode >= LED_MODE_COUNT || cmd_queue == NULL) {
        return false;
    }
    led_cmd_s cmd = { .kind = CMD_MODE, .mode = mode, .period_ms = period_ms };
    return xQueueSend(cmd_queue, &cmd, 0) == pdPASS;
}

bool led_set_color(headlight_rgb_s c)
{
    led_cmd_s cmd = { .kind = CMD_COLOR, .color = c };
    return cmd_queue != NULL && xQueueSend(cmd_queue, &cmd, 0) == pdPASS;
}

bool led_set_brightness(uint8_t percent)
{
    led_cmd_s cmd = { .kind = CMD_BRIGHTNESS, .brightness = percent };
    return percent <= 100 && cmd_queue != NULL && xQueueSend(cmd_queue, &cmd, 0) == pdPASS;
}

bool led_has_color(void)
{
    return board_headlight() != NULL;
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

/* --- Timer callback (timer task context, keep short, never block) --- */

static void blink_cb(TimerHandle_t t)
{
    (void)t;
    if (cur_mode != LED_MODE_BLINK) {
        return;     /* stale expiry after a mode change */
    }
    lit = !lit;
    write_pin(lit);
}

/* --- Task --- */

static void apply(const led_cmd_s *cmd)
{
    if (cmd->kind == CMD_COLOR) {
        color = cmd->color;
        if (cur_mode == LED_MODE_ON) {
            write_pin(true);
        }
        return;
    }
    if (cmd->kind == CMD_BRIGHTNESS) {
        if (headlight != NULL) {
            (void)headlight_set_brightness(headlight, cmd->brightness);
        }
        return;
    }

    uint16_t period = (cmd->period_ms != 0) ? cmd->period_ms : LED_BLINK_DEFAULT_MS;
    if (period < 2 * portTICK_PERIOD_MS) {
        period = 2 * portTICK_PERIOD_MS;    /* blink needs at least 1 tick per half */
    }

    cur_mode = cmd->mode;

    if (cmd->mode == LED_MODE_BLINK) {
        lit = true;
        write_pin(true);
        /* Also starts the timer. Command goes through the timer task's queue. */
        if (xTimerChangePeriod(blink_timer, pdMS_TO_TICKS(period / 2), 0) != pdPASS) {
            LOG_W("timer command queue full");
        }
    } else {
        (void)xTimerStop(blink_timer, 0);
        write_pin(cmd->mode == LED_MODE_ON);
    }
    LOG_D("%s %u ms", led_mode_name(cmd->mode), period);
}

static void initialize(void)
{
    headlight = board_headlight();
    if (headlight != NULL) {
        (void)headlight_set_brightness(headlight, HEADLIGHT_START_BRIGHTNESS);
    } else {
#if !CONFIG_MUNINK_REVA
        gpio_reset_pin(LED_PIN);
        gpio_set_direction(LED_PIN, GPIO_MODE_OUTPUT);
#endif
    }
    write_pin(false);

    cmd_queue = xQueueCreate(LED_QUEUE_DEPTH, sizeof(led_cmd_s));
    configASSERT(cmd_queue != NULL);

    blink_timer = xTimerCreate("led_blink", pdMS_TO_TICKS(LED_BLINK_DEFAULT_MS / 2),
                               pdTRUE, NULL, blink_cb);
    configASSERT(blink_timer != NULL);
}

void task_led(void *arg)
{
    (void)arg;

    initialize();
    task_sync();

    led_cmd_s cmd;
    for (;;) {
        if (xQueueReceive(cmd_queue, &cmd, portMAX_DELAY) == pdPASS) {
            apply(&cmd);
        }
    }
}
