# munink UX: light, screen, button

What a unit shows and how it responds. Code: `firmware/lib/led_pattern.c`
(light), `firmware/lib/button.c` (gestures), `firmware/lib/bus_view.c`
(screen), `firmware/xiao/main/task_button.c` (what each gesture does).

## Status light (headlights)

The highest row that applies wins.

| State | Light |
|---|---|
| Low battery, turning off | Red, 3 s |
| Error (hot or cold battery, charger fault, 511 fetch failed, screen draw failed) | Red blinking, 5 s |
| Button felt | One white blink |
| Arrivals fetched | One white blink |
| Setup mode | White, slow breathing (3 s) |
| On USB, charging | Amber |
| On USB, full | Green |
| Wi-Fi connecting | White, quicker fade (1 s) |
| Wi-Fi connected | Solid white |

The prototype's LED is one color and on/off only: breathing and fading show
as slow and fast blinks.

## Screen

Arrivals as before, plus battery % and the time the unit woke in the top
right ("82%", "woke 7:42"). Either line is left out if the arrivals already
use that space, or if it isn't known yet. The clock comes from the 511
server's time, so the wake time appears after the first fetch following a
power loss.

## Button (rev A)

The rear button goes on **J8** (IO4, R20 pull-up): the C6 reads it directly,
so presses are instant and release is seen. SW2 on the board (and J7) sits on
the charger's TS/MR pin and still works for bench use, but the charger only
reports hold times, so its clicks start their refresh 0.3 s into the press.

| Gesture | How | Does |
|---|---|---|
| Click | Press and let go within 2 s | Refresh the arrivals (on release) |
| Press | Hold 2 s | Status screen for 10 s: battery, Wi-Fi, wake time, firmware version |
| Long press | Hold 5 s | Off (deep sleep). The button or a hard shake turns it back on. |
| Hold on boot | Hold while turning on or waking it | Setup mode |

- Every press gives one white blink as it goes down.
- Holding past 2 s to a long press shows the status screen first, then turns off.
- A press that wakes the unit isn't also a click.
- The charger's own long-press action is off (it only reached the charger's
  button anyway).

## Battery

On battery, at 3 % or under (or under 3.35 V) for two checks in a row
(30 s apart): red light, "Battery low" on the screen, then the charger's ship
mode until USB is plugged in. If USB brings it straight back (a flaky
connection), it stays on.

## CLI to try it

```
led                  state, event, and whether the CLI has the light
led net setup        try a look: net none|connecting|connected|setup
led power charging   power battery|charging|full
led event error      event fetched|button|error|low-battery
led color 0xff5000   by-hand color as hex (also #ff5000, a name, or r g b)
led auto             hand the light back after on/off/blink/color
button               gesture counts and charger interrupts seen
button press         act out click|press|long-press|hold-on-boot|down
display status       the status screen
```
