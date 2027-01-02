/*
 * task_button.c
 *
 * See task_button.h.
 *
 * Flow: the charger pulses ~INT low -> GPIO interrupt -> task notify ->
 * this task reads the charger status (board_charger_status), which hands
 * any WAKE1/WAKE2 flags to flags_hook(). Flags found by other readers
 * (charge.c, the CLI) come through the same hook, so none are lost. The
 * gesture engine (lib/button.c) turns flags, interrupts and time into
 * gestures, and act() carries them out.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2027 haleighv
 * SPDX-License-Identifier: MIT
 */
#define LOG_TAG "button"
#include "task_button.h"
#include "board.h"
#include "charge.h"
#include "log.h"
#include "mode.h"
#include "task_display.h"
#include "task_led.h"
#include "task_utilities.h"

#include <string.h>

#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

#if CONFIG_MUNINK_REVA     /* the prototype has no charger, so no button */

#define BOOT_WINDOW_MS      4000    /* WAKE2 this soon after boot = hold on boot */
#define FLAG_QUEUE_DEPTH    8
#define NOTE_INTERRUPT      0x01    /* task notification bits */
#define NOTE_QUEUE          0x02
#define NOTE_PIN            0x04
#define PIN_DEBOUNCE_MS     30

typedef struct {
    bool     wake1, wake2;
    bool     interrupt;         /* an ~INT edge, flags or not */
    bool     simulated;
    uint8_t  gesture;           /* simulated */
    uint32_t at_ms;
} button_msg_s;

static TaskHandle_t      task;
static QueueHandle_t     queue;
static SemaphoreHandle_t stats_lock;
static button_s          engine;        /* charger's button: SW2, J7 */
static button_pin_s      pin_engine;    /* J8 on IO4: the rear button */
static button_stats_s    stats;

static uint32_t uptime_ms(void)
{
    return (uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS);
}

/* --- Interrupt and hook --- */

static void IRAM_ATTR int_isr(void *arg)
{
    (void)arg;
    BaseType_t woken = pdFALSE;
    if (task != NULL) {
        xTaskNotifyFromISR(task, NOTE_INTERRUPT, eSetBits, &woken);
    }
    portYIELD_FROM_ISR(woken);
}

static void IRAM_ATTR pin_isr(void *arg)
{
    (void)arg;
    BaseType_t woken = pdFALSE;
    if (task != NULL) {
        xTaskNotifyFromISR(task, NOTE_PIN, eSetBits, &woken);
    }
    portYIELD_FROM_ISR(woken);
}

static bool pin_pressed(void)
{
    return gpio_get_level(PIN_BTN2) == 0;
}

/* Any task that reads the charger status lands here when it found flags */
static void flags_hook(bool wake1, bool wake2)
{
    button_msg_s m = { .wake1 = wake1, .wake2 = wake2, .at_ms = uptime_ms() };
    if (queue == NULL || xQueueSend(queue, &m, 0) != pdPASS) {
        LOG_W("button flags dropped");
        return;
    }
    if (xTaskGetCurrentTaskHandle() != task) {
        (void)xTaskNotify(task, NOTE_QUEUE, eSetBits);
    }
}

/* --- Public --- */

bool button_simulate(button_gesture_t g)
{
    button_msg_s m = { .simulated = true, .gesture = (uint8_t)g, .at_ms = uptime_ms() };
    if (g <= BUTTON_NONE || g >= BUTTON_GESTURE_COUNT || queue == NULL || xQueueSend(queue, &m, 0) != pdPASS) {
        return false;
    }
    (void)xTaskNotify(task, NOTE_QUEUE, eSetBits);
    return true;
}

void button_get_stats(button_stats_s *out)
{
    if (stats_lock == NULL) {
        memset(out, 0, sizeof(*out));
        return;
    }
    xSemaphoreTake(stats_lock, portMAX_DELAY);
    *out = stats;
    xSemaphoreGive(stats_lock);
}

/* --- Gestures --- */

/* from_pin: the J8 button (press and release seen directly); otherwise
 * the charger's button (SW2, J7), which only reports hold times */
static void act(button_gesture_t g, bool from_pin)
{
    bool normal = (mode_get() == MODE_NORMAL);

    xSemaphoreTake(stats_lock, portMAX_DELAY);
    stats.counts[g]++;
    stats.last = g;
    stats.last_ms = uptime_ms();
    xSemaphoreGive(stats_lock);
    LOG_I("%s", button_gesture_name(g));

    switch (g) {
    case BUTTON_DOWN:
        (void)led_event(LED_EVENT_BUTTON);
        /* The charger can't say when its button is let go, so a click
         * there is only certain ~2 s in: start the refresh now instead */
        if (!from_pin && normal && !engine.from_boot) {
            (void)display_request(DISP_REQ_BUS);
        }
        break;
    case BUTTON_CLICK:
        if (from_pin && normal) {
            (void)display_request(DISP_REQ_BUS);
        }
        break;
    case BUTTON_PRESS:
        if (normal) {
            (void)display_request(DISP_REQ_STATUS);
        }
        break;
    case BUTTON_LONG_PRESS:
        (void)display_request(DISP_REQ_OFF_BUTTON);
        break;
    case BUTTON_HOLD_ON_BOOT:
        if (normal) {
            LOG_I("held on boot: restarting into setup");
            mode_restart_into_setup();
        }
        break;
    default:
        break;
    }
}

static void feed(const button_msg_s *m)
{
    button_gesture_t out[BUTTON_MAX_OUT];
    uint8_t n = button_feed(&engine, m->wake1, m->wake2, m->interrupt, m->at_ms, out);
    for (uint8_t i = 0; i < n; i++) {
        act(out[i], false);
    }
}

static void pin_update(void)
{
    button_gesture_t out[BUTTON_MAX_OUT];
    uint8_t n = button_pin_update(&pin_engine, pin_pressed(), uptime_ms(), out);
    for (uint8_t i = 0; i < n; i++) {
        act(out[i], true);
    }
}

/* --- Task --- */

static void initialize(void)
{
    task = xTaskGetCurrentTaskHandle();
    queue = xQueueCreate(FLAG_QUEUE_DEPTH, sizeof(button_msg_s));
    stats_lock = xSemaphoreCreateMutex();
    configASSERT(queue != NULL && stats_lock != NULL);

    /* Boot is uptime 0; the window covers a press that turned it on */
    button_init(&engine, BOARD_BUTTON_WAKE1_MS, BOARD_BUTTON_WAKE2_MS, BOARD_BUTTON_LONG_S * 1000u,
                0, BOOT_WINDOW_MS);
    board_set_button_hook(flags_hook);

    /* ~INT: open drain with R1 to 3V3, pulses low */
    gpio_config_t io = {
        .pin_bit_mask = 1ULL << PIN_CHG_INT,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .intr_type = GPIO_INTR_NEGEDGE,
    };
    ESP_ERROR_CHECK(gpio_config(&io));
    esp_err_t err = gpio_install_isr_service(0);
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {    /* already installed is fine */
        LOG_E("isr service: %s", esp_err_to_name(err));
    }
    ESP_ERROR_CHECK(gpio_isr_handler_add(PIN_CHG_INT, int_isr, NULL));

    /* J8 button: R20 pulls IO4 up, the button shorts it to GND */
    gpio_config_t btn = {
        .pin_bit_mask = 1ULL << PIN_BTN2,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .intr_type = GPIO_INTR_ANYEDGE,
    };
    ESP_ERROR_CHECK(gpio_config(&btn));
    ESP_ERROR_CHECK(gpio_isr_handler_add(PIN_BTN2, pin_isr, NULL));
    /* Down now: the press that woke it (or held while turning on) */
    button_pin_init(&pin_engine, BOARD_BUTTON_WAKE2_MS, BOARD_BUTTON_LONG_S * 1000u, PIN_DEBOUNCE_MS,
                    pin_pressed(), uptime_ms());
}

void task_button(void *arg)
{
    (void)arg;

    initialize();
    task_sync();

    /* Flags latched before we were listening: the press that turned it on */
    bq25180_status_s st;
    (void)board_charger_status(&st);
    charge_update_led();

    for (;;) {
        uint32_t now = uptime_ms();
        uint32_t wait = button_wait_ms(&engine, now);
        uint32_t pin_wait = button_pin_wait_ms(&pin_engine, now);
        if (pin_wait < wait) {
            wait = pin_wait;
        }
        TickType_t ticks = (wait == UINT32_MAX) ? portMAX_DELAY : pdMS_TO_TICKS(wait) + 1;

        uint32_t note = 0;
        (void)xTaskNotifyWait(0, UINT32_MAX, &note, ticks);
        if (note & NOTE_INTERRUPT) {
            xSemaphoreTake(stats_lock, portMAX_DELAY);
            stats.interrupts++;
            xSemaphoreGive(stats_lock);
            /* Reading the status sends any flags through the hook first */
            bool had_flags = false;
            if (board_charger_status(&st) == 0) {
                had_flags = st.wake1 || st.wake2;
                charge_update_led();
            }
            if (!had_flags) {
                button_msg_s m = { .interrupt = true, .at_ms = uptime_ms() };
                feed(&m);       /* maybe the long press */
            }
        }

        button_msg_s m;
        while (xQueueReceive(queue, &m, 0) == pdPASS) {
            if (m.simulated) {
                act((button_gesture_t)m.gesture, true);
            } else {
                m.interrupt = true;
                feed(&m);
            }
        }

        button_gesture_t g = button_tick(&engine, uptime_ms());
        if (g != BUTTON_NONE) {
            act(g, false);
        }
        pin_update();       /* edges, debounce and hold times */
    }
}

#endif /* CONFIG_MUNINK_REVA */
