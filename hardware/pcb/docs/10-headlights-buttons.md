# 10. Headlights and buttons

## What they do

- **Headlights:** two 3 mm common-anode RGB LEDs, one in each headlight on the bus's front face. They show charging and status (Wi-Fi setup, fetching, errors, shutting down). Both always show the same color.
- **Button:** one user button on the rear wall beside the USB-C, wired to J7. SW2 on the board is the same button for bench work. The BQ25180 charger times the presses, so one button covers wake, off, setup and a hardware off that works even if the firmware hangs.
- **Spare button:** J8 is a second button input on IO4, unpopulated. It's there so a second button can be added later without a new board.

The LEDs and the rear button sit in the shell, so they're hand-wired to through-hole pads, like the USB-C.

## Parts

<!-- gen:parts Headlights and buttons -->
| Ref | Value | Footprint | MPN | LCSC | JLC | Position X, Z, rot |
|---|---|---|---|---|---|---|
| J6 | Headlights (wires) | `PinHeader_1x08_P2.54mm_Vertical` |  | hand-solder |  | 2.0, 26.0, 0° |
| R14 | 470 | `R_0402_1005Metric` | 0402WGF4700TCE | C25117 | B | 6.0, 8.5, 90° |
| R15 | 220 | `R_0402_1005Metric` | 0402WGF2200TCE | C25091 | B | 8.0, 8.5, 90° |
| R16 | 100 | `R_0402_1005Metric` | 0402WGF1000TCE | C25076 | B | 10.0, 8.5, 90° |
| R17 | 470 | `R_0402_1005Metric` | 0402WGF4700TCE | C25117 | B | 12.0, 8.5, 90° |
| R18 | 220 | `R_0402_1005Metric` | 0402WGF2200TCE | C25091 | B | 14.0, 8.5, 90° |
| R19 | 100 | `R_0402_1005Metric` | 0402WGF1000TCE | C25076 | B | 16.0, 8.5, 90° |
| J7 | Button (wires) | `PinHeader_1x02_P2.54mm_Vertical` |  | hand-solder |  | 79.6, 42.5, 270° |
| J8 | Button 2 (wires, spare) | `PinHeader_1x02_P2.54mm_Vertical` |  | hand-solder |  | 73.0, 42.5, 270° |
| R20 | 10k | `R_0402_1005Metric` | 0402WGF1002TCE | C25744 | B | 70.0, 42.5, 0° |
<!-- /gen -->

## Pin map

<!-- gen:pins Headlights and buttons -->
**J6 Headlights (wires)**

| Pad | Pin | Net |
|---|---|---|
| 1 | A1 | `3V3` |
| 2 | R1 | `HL1_R` |
| 3 | G1 | `HL1_G` |
| 4 | B1 | `HL1_B` |
| 5 | A2 | `3V3` |
| 6 | R2 | `HL2_R` |
| 7 | G2 | `HL2_G` |
| 8 | B2 | `HL2_B` |
<!-- /gen -->

## Connections to other subsystems

<!-- gen:links Headlights and buttons -->
| Net | Here | Also in | Test point |
|---|---|---|---|
| `3V3` | J6.1, J6.5, R20.1 | 3V3 buck, Charger, E-paper, MCU, Sensors | TP4 |
| `BTN2` | J8.1, R20.2 | MCU |  |
| `CHG_TS` | J7.1 | Charger |  |
| `LED_B` | R16.1, R19.1 | MCU |  |
| `LED_G` | R15.1, R18.1 | MCU |  |
| `LED_R` | R14.1, R17.1 | MCU |  |
<!-- /gen -->

## Design notes

- **Pads at the board edges:**
  - **J6:** on the front edge, 2 mm from the edge, nearest the headlights.
  - **J7 and J8:** on the top edge toward the rear, nearest the USB-C.
  - All three are 2.54 mm through-hole pads. Solder the wires from the parts side and trim them flush on the panel side: there's only 2 mm between the board and the display wall there.
- **LED wiring:**
  - Each headlight uses 4 wires: anode (A) and the R, G and B cathodes.
  - J6 order: A1 R1 G1 B1 for headlight 1, then A2 R2 G2 B2 for headlight 2.
  - Both anodes go to `3V3`.
- **Drive:**
  - The ESP32 sinks the cathodes: `LED_R` on IO14, `LED_G` on IO15, `LED_B` on IO5. Low = on.
  - Each line drives both LEDs through separate resistors (R14 to R19), so a small Vf mismatch can't make one LED hog the current.
- **Resistors:** red 470 Ω, green 220 Ω, blue 100 Ω.
  - That's about 2 to 5 mA per color per LED, so at most about 10 mA on one pin.
  - Blue and green need about 2.8 to 3.1 V, which leaves little headroom on 3.3 V. Pick LEDs with a low typical blue Vf, and set the color balance in PWM.
- **No sleep current:** with the pins high or floating, no current flows. In deep sleep, hold the three pins high (`gpio_hold_en`) so the LEDs stay off.
- **Strapping:** IO15 is a strapping pin, and IO4/IO5 are sampled at reset. The LEDs only pull these pins toward 3V3, which matches their default high, so boot is unaffected.
- **Why not WS2812 or SK6805:** they draw about 0.5 to 1 mA each when idle, which is more than the whole board's sleep budget. They also want 3.7 V or more.
- **Button on TS/MR:**
  - J7 and SW2 short `CHG_TS` to GND, in parallel with the NTC (RT1). The charger tells a press apart from the NTC because a press pulls the pin all the way to 0 V.
  - Pressing the button while charging pauses charging until it's released.
  - On battery, the charger polls the pin to look for presses, which adds a little sleep current. Measure it at JP1.
- **Spare button J8:** IO4 is a deep-sleep wake pin. R20 (10 kΩ) pulls it up. The button shorts it to GND.

## Firmware

**Button.** The charger times presses on TS/MR and raises `CHG_INT` (IO1, a wake pin). Read its flag registers to tell the press lengths apart:

| Press | Charger timer | Suggested action |
|---|---|---|
| 0.3 s or 1 s (`MR_WAKE1_TIMER`) | WAKE1 | Wake, or refresh now |
| 2 s or 3 s (`MR_WAKE2_TIMER`) | WAKE2 | Turn off, or switch mode |
| about 10 s (`MR_LPRESS`, 5 to 20 s) | Long press | Ship mode (hard off, about 3 µA) |

- The charger only detects presses longer than 0.3 s, so very quick taps don't register.
- Hold-to-enter Wi-Fi setup can be timed in firmware after WAKE2.

**Headlights.** Use LEDC PWM on IO14, IO15 and IO5 with the outputs inverted, because low = on. Suggested colors:

| State | Color |
|---|---|
| Charging | Amber, solid |
| Charged | Green, solid, then off after about 10 s |
| Wi-Fi setup | Blue, breathing |
| Connecting or fetching | Blue, short blink |
| Error (no Wi-Fi, 511 failed) | Red, two blinks |
| Shutting down | White, one fade out |
| Low battery | Red, one blink on each wake |

**Charging light.**
- The BQ25180 has no STAT pin, so the ESP32 drives the charging color from `STAT0`.
- Plugging in USB raises `CHG_INT` and wakes it. While on USB it stays awake to keep the light on.

## Bring-up and test

| Check | How | Expected |
|---|---|---|
| Each color, each LED | Drive IO14, IO15, IO5 low one at a time | Both headlights show red, then green, then blue |
| LED current | Meter in series with one anode wire | About 2 to 5 mA per color |
| Off in sleep | Deep sleep with the pins held high | LEDs dark, sleep current unchanged |
| Button, short | Press J7's button about 0.5 s | `CHG_INT` (TP15) pulses low; WAKE1 flag set |
| Button, long | Hold about 10 s on battery | Board turns off; a 2 s press brings it back |
| Spare button | Short J8's pins | IO4 reads low |

## Risks and rev B ideas

- **Blue/green headroom:** at the low end of the 3V3 tolerance, blue may be dim. If so, lower R16 and R19.
- **Wire strain:** the wires can pull on the pads. Glue or zip-tie the wires to the shell near the pads.
- **Light pipe or daughter board:** if hand-wiring 16 LED joints is a pain, rev B could put SMD LEDs on a small board behind the front face.
