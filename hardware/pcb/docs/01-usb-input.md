# 1. USB input

## What it does

Brings 5 V and the USB 2.0 full-speed data pair in from the USB-C port on the bus's face. The port is a separate breakout wired to the board by hand. VBUS feeds the charger; D+ and D- go straight to the ESP32-C6's built-in USB Serial/JTAG controller, which handles flashing and the debug console. There is no USB-to-UART chip.

## Parts

<!-- gen:parts USB input -->
| Ref | Value | Footprint | MPN | LCSC | JLC | Position X, Z, rot |
|---|---|---|---|---|---|---|
| J1 | USB wires (TH) | `PinHeader_1x04_P2.54mm_Vertical` |  | hand-solder |  | 54.0, 3.3, 90° |
| J2 | USB wires (JST PH4) | `JST_PH_B4B-PH-SM4-TB_1x04-1MP_P2.00mm_Vertical` | B4B-PH-SM4-TB(LF)(SN) | C160354 | E | 66.0, 5.6, 0° |
| D1 | USBLC6-2SC6 | `SOT-23-6` | USBLC6-2SC6 | C7519 | E | 63.0, 13.5, 0° |
<!-- /gen -->

## Pin map

**J1 and J2** are wired in parallel with the same order: pin 1 `VBUS`, 2 `USB_DN` (D-), 3 `USB_DP` (D+), 4 `GND`. Silk on both reads "V D- D+ G".

<!-- gen:pins USB input -->
**J1 USB wires (TH)**

| Pad | Pin | Net |
|---|---|---|
| 1 | VBUS | `VBUS` |
| 2 | D- | `USB_DN` |
| 3 | D+ | `USB_DP` |
| 4 | GND | `GND` |

**J2 USB wires (JST PH4)**

| Pad | Pin | Net |
|---|---|---|
| 1 | VBUS | `VBUS` |
| 2 | D- | `USB_DN` |
| 3 | D+ | `USB_DP` |
| 4 | GND | `GND` |
| MP | MP | not connected |

**D1 USBLC6-2SC6**

| Pad | Pin | Net |
|---|---|---|
| 1 | IO1 | `USB_DP` |
| 2 | GND | `GND` |
| 3 | IO2 | `USB_DN` |
| 4 | IO2 | `USB_DN` |
| 5 | VBUS | `VBUS` |
| 6 | IO1 | `USB_DP` |
<!-- /gen -->

## Connections to other subsystems

<!-- gen:links USB input -->
| Net | Here | Also in | Test point |
|---|---|---|---|
| `USB_DN` | J1.2, J2.2, D1.3, D1.4 | MCU | TP8 |
| `USB_DP` | J1.3, J2.3, D1.1, D1.6 | MCU | TP7 |
| `VBUS` | J1.1, J2.1, D1.5 | Charger | TP1 |
<!-- /gen -->

## Design notes

- **Two connector options.** J2 (JST PH, 2.0 mm, vertical SMD) is assembled by JLC, so the face port can plug in with a crimped JST cable. J1 (0.1" through-hole header) is left empty for hand-soldered wires or a pin header. Use one or the other; an empty footprint is only a few mm of stub on the data lines, which is harmless at 12 Mbit/s.
- **ESD:** D1 (USBLC6-2SC6) clamps D+, D- and VBUS to GND right where the cable enters the board. Pins 1 and 6 are D+, 3 and 4 are D-, 5 is VBUS, 2 is GND.
- **No CC resistors on this board.** USB-C sources only turn on VBUS after they see 5.1 kΩ from each CC pin to GND. The face-mounted breakout must have those resistors (most "USB-C 16-pin" breakouts do). Without them, USB-A to C cables still work but C to C chargers won't.
- **No series resistors on D+/D-.** The ESP32-C6's USB PHY is designed to connect directly.
- **Wiring:** keep the D+/D- pair twisted and short (under about 10 cm). Keep GND in the same bundle.
- **VBUS** goes straight to the charger's `IN` pin with C1 (1 µF) at the charger. There is no fuse; the BQ25180's input current limit (500 mA by default) limits what the board draws.

## Firmware

- USB enumerates as Espressif's "USB JTAG/serial debug unit" (VID 0x303A, PID 0x1001). `esptool` can reset into download mode over it, so the BOOT button is only needed if the firmware disables or crashes the USB peripheral.
- USB is unavailable in deep sleep. During development, keep the chip awake for a few seconds after boot so the host can reconnect.

## Bring-up and test

| Check | Where | Expected |
|---|---|---|
| VBUS present | TP1 (`VBUS`) | 4.75 to 5.25 V with USB plugged in |
| Data lines | TP7 (`USB_DP`), TP8 (`USB_DN`) | idle: D+ about 3.3 V (ESP32 pull-up), D- near 0 V |
| Enumeration | host PC | new serial port appears (`/dev/cu.usbmodem*` on macOS) |

If VBUS is there but nothing enumerates, swap D+ and D- at the breakout first: that is the most common wiring mistake.

## Risks and rev B ideas

- If the breakout lacks CC resistors, add two 5.1 kΩ resistors on the breakout, or on rev B put a USB-C receptacle footprint with CC resistors on this board.
