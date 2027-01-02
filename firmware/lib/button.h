/*
 * button.h
 *
 * Button gestures from the charger's pushbutton timer. Portable (no HAL,
 * no RTOS), host-tested.
 *
 * The rev A button is on the BQ25180's TS/MR pin, not on a GPIO, so the
 * C6 never sees the button itself. The charger times each press and
 * raises ~INT:
 *   - WAKE1 once it has been held wake1_ms (300 ms)
 *   - WAKE2 once it has been held wake2_ms (2 s)
 *   - a plain interrupt (no flag) once it has been held long_ms (5 s)
 * There's no "released" signal and no "held now" bit. So:
 *
 *   gesture          seen as                                  reported
 *   down             WAKE1                                    at once (for feedback)
 *   click            WAKE1, then no WAKE2 in time             wake2 - wake1 + 300 ms later
 *   press            WAKE2                                    at once
 *   long press       interrupt about long - wake2 after WAKE2 at once
 *   hold on boot     WAKE2 within boot_window_ms of boot      at once (instead of press)
 *
 * The charger raises WAKE1 again around the time the button is let go
 * (seen on rev A: a second WAKE1 about 1.8 to 2 s after the first on a
 * click, and about 0.3 s after a long press). So a WAKE1 or WAKE2 while a
 * press is still being decided belongs to that press, and one within
 * BUTTON_QUIET_MS after a gesture finished is ignored. Two presses
 * closer together than that count as one.
 *
 * A click needs a press of at least wake1_ms; a shorter tap isn't seen
 * by the charger at all. A press that goes on to a long press reports
 * both. A down within the boot window is the press that turned the unit
 * on, so it never becomes a click, and holding on after a hold on boot
 * doesn't become a long press.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2027 haleighv
 * SPDX-License-Identifier: MIT
 */
#ifndef BUTTON_H
#define BUTTON_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    BUTTON_NONE = 0,
    BUTTON_DOWN,
    BUTTON_CLICK,
    BUTTON_PRESS,
    BUTTON_LONG_PRESS,
    BUTTON_HOLD_ON_BOOT,
    BUTTON_GESTURE_COUNT
} button_gesture_t;

#define BUTTON_CLICK_MARGIN_MS  300     /* wait past the expected WAKE2 */
#define BUTTON_LONG_EARLY_MS    700     /* long press interrupt window around */
#define BUTTON_LONG_LATE_MS     1000    /*   the expected time */
#define BUTTON_QUIET_MS         1000    /* after a gesture: repeat flags ignored */
#define BUTTON_MAX_OUT          3

typedef struct {
    uint32_t wake1_ms;
    uint32_t wake2_ms;
    uint32_t long_ms;
    uint32_t boot_window_ms;
    uint32_t boot_ms;           /* uptime at boot (usually 0) */
    uint8_t  state;
    bool     from_boot;         /* this press started in the boot window */
    uint32_t since_ms;          /* time of the last WAKE1 or WAKE2 */
    bool     ended;             /* a gesture finished at ended_ms */
    uint32_t ended_ms;
} button_s;

/* Times as set in the charger. boot_ms is the uptime counted as boot. */
void button_init(button_s *b, uint32_t wake1_ms, uint32_t wake2_ms, uint32_t long_ms,
                 uint32_t boot_ms, uint32_t boot_window_ms);

/* One charger read at now_ms: its WAKE1/WAKE2 flags, and whether it was
 * for an interrupt. An interrupt with neither flag may be the long press
 * (or a charging interrupt, which is ignored). Writes up to
 * BUTTON_MAX_OUT gestures to out and returns how many. */
uint8_t button_feed(button_s *b, bool wake1, bool wake2, bool interrupt, uint32_t now_ms,
                    button_gesture_t out[BUTTON_MAX_OUT]);

/* Call when button_wait_ms() runs out (or any time): reports a click
 * once WAKE2 is overdue. Returns BUTTON_NONE otherwise. */
button_gesture_t button_tick(button_s *b, uint32_t now_ms);

/* How long until button_tick() has something to decide, or UINT32_MAX */
uint32_t button_wait_ms(const button_s *b, uint32_t now_ms);

/* --- A button on a GPIO (rev A: J8, IO4) ---
 *
 * The pin is read directly, so press and release are both seen:
 *   down          the press (debounced)
 *   click         let go before press_ms
 *   press         still held at press_ms (reported then, not at release)
 *   long press    still held at long_ms
 *   hold on boot  already down at boot and held to press_ms (instead of press)
 * A press that was already down at boot never becomes a click or a long
 * press. Call button_pin_update() on every edge and whenever
 * button_pin_wait_ms() runs out. */
typedef struct {
    uint32_t press_ms;
    uint32_t long_ms;
    uint32_t debounce_ms;
    bool     raw;               /* last level read */
    uint32_t raw_ms;            /* when it last changed */
    bool     down;              /* debounced */
    uint32_t down_ms;
    uint8_t  fired;             /* 0 nothing yet, 1 press (or hold on boot), 2 long */
    bool     from_boot;
} button_pin_s;

/* pressed_now: the level at boot, at now_ms */
void button_pin_init(button_pin_s *b, uint32_t press_ms, uint32_t long_ms, uint32_t debounce_ms,
                     bool pressed_now, uint32_t now_ms);

uint8_t button_pin_update(button_pin_s *b, bool pressed, uint32_t now_ms, button_gesture_t out[BUTTON_MAX_OUT]);

uint32_t button_pin_wait_ms(const button_pin_s *b, uint32_t now_ms);

const char *button_gesture_name(button_gesture_t g);
bool        button_gesture_from_str(const char *s, button_gesture_t *out);

#ifdef __cplusplus
}
#endif

#endif /* BUTTON_H */
