# 2. Charger (BQ25180)

## What it does

U1 is a single-cell Li-ion linear charger with power path:

- **Charging:** charges the cell from `VBUS` (constant current, then constant voltage at 4.2 V by default).
- **Power path:** `VSYS` is regulated to 4.5 V from USB when it's plugged in, and switches to the battery when it isn't.
- **Ship mode:** disconnects the battery from `VSYS` completely (about 3 µA drain, no system power) until the user button is pressed or USB is plugged in. This is the "off" switch for shipping a gift.
- **I2C:** every setting is programmable over I2C at address 0x6A.

## Parts

<!-- gen:parts Charger -->
| Ref | Value | Footprint | MPN | LCSC | JLC | Position X, Z, rot |
|---|---|---|---|---|---|---|
| U1 | BQ25180 | `TI_DSBGA-8_YBG_P0.4mm` | BQ25180YBGR | C3682423 | E | 55.0, 15.0, 90° |
| C1 | 1u 25V | `C_0603_1608Metric` | CL10A105KB8NNNC | C15849 | B | 58.0, 12.4, 0° |
| C2 | 10u 10V | `C_0603_1608Metric` | CL10A106KP8NNNC | C19702 | B | 58.6, 15.2, 90° |
| C3 | 1u 10V | `C_0402_1005Metric` | CL05A105KA5NQNC | C52923 | B | 58.0, 18.2, 0° |
| RT1 | NTC 10k B3435 | `R_0402_1005Metric` | NCP15XH103F03RC | C77131 | E | 52.6, 17.6, 90° |
| SW2 | BTN | `SW_Push_1P1T_XKB_TS-1187A` | TS-1187A-B-A-B | C318884 | B | 22.5, 20.0, 0° |
| R1 | 10k | `R_0402_1005Metric` | 0402WGF1002TCE | C25744 | B | 52.2, 12.4, 0° |
<!-- /gen -->

## Pin map

<!-- gen:pins Charger -->
**U1 BQ25180**

| Pad | Pin | Net |
|---|---|---|
| A1 | ~{INT} | `CHG_INT` |
| A2 | IN | `VBUS` |
| B1 | SCL | `I2C_SCL` |
| B2 | SYS | `VSYS` |
| C1 | SDA | `I2C_SDA` |
| C2 | BAT | `VBAT` |
| D1 | TS/~{MR} | `CHG_TS` |
| D2 | GND | `GND` |
<!-- /gen -->

## Connections to other subsystems

<!-- gen:links Charger -->
| Net | Here | Also in | Test point |
|---|---|---|---|
| `3V3` | R1.2 | 3V3 buck, E-paper, Headlights and buttons, MCU, Sensors | TP4 |
| `CHG_INT` | U1.A1, R1.1 | MCU | TP15 |
| `CHG_TS` | U1.D1, RT1.1, SW2.1 | Headlights and buttons |  |
| `I2C_SCL` | U1.B1 | Battery, MCU, Sensors | TP14 |
| `I2C_SDA` | U1.C1 | Battery, MCU, Sensors | TP13 |
| `VBAT` | U1.C2, C3.1 | Battery | TP3 |
| `VBUS` | U1.A2, C1.1 | USB input | TP1 |
| `VSYS` | U1.B2, C2.1 | 3V3 buck | TP2 |
<!-- /gen -->

## Design notes

- **Capacitors per the datasheet:** at least 1 µF on `IN` (C1), at least 10 µF on `SYS` (C2), at least 1 µF on `BAT` (C3). C1 is a 50 V part because `VBUS` sees hot-plug spikes.
- **TS/MR pin does two jobs:**
  - RT1 (10 kΩ NTC, B = 3435) from TS/MR to GND lets the charger pause charging when it's too cold or too hot (JEITA). The default thresholds are about 0, 10, 45 and 60 °C.
  - The user button shorts the same pin to GND: SW2 on the board, or the rear button wired to J7 (see [10-headlights-buttons.md](10-headlights-buttons.md)). The charger tells a button press apart from the NTC because a press pulls the pin all the way to 0 V.
  - RT1 sits on the board next to U1, not in the battery, so it senses board temperature. Adafruit's 2-wire packs have no thermistor lead, so this is the best available.
- **`~INT`** is open-drain and sends 128 µs low pulses on faults and status changes. R1 (10 kΩ) pulls it up to `3V3`. It goes to IO1, which can wake the ESP32 from deep sleep.
- **Package:** 8-ball DSBGA with 0.4 mm pitch. The land pattern (`munink.pretty/TI_DSBGA-8_YBG_P0.4mm`) uses 0.23 mm non-solder-mask-defined pads, per the datasheet. It needs JLC's Standard assembly and X-ray inspection.

## Power-on defaults (from the datasheet register map)

| Setting | Register | Default |
|---|---|---|
| Charge voltage VBATREG | 0x3 | 4.2 V |
| Charge current ICHG | 0x4 | **10 mA** |
| Input current limit ILIM | 0x8 | 500 mA |
| SYS regulation (USB present) | 0xA | 4.5 V |
| Battery undervoltage lockout (BUVLO) | 0x6 | 3.0 V |
| Battery discharge current limit | 0x6 | 1000 mA |
| Termination current | 0x5 | 10 % of ICHG |
| Fast-charge safety timer | 0x7 | 6 h |
| I2C watchdog | 0x7 | 160 s, then **registers reset to defaults** |
| Button long press | 0x8, 0x9 | 10 s, enters ship mode |

## Firmware

Run this at every boot, and again after every wake from deep sleep, since a reset or watchdog can restore the defaults:

1. **Turn off the watchdog:** set `IC_CTRL` (0x7) bits 1:0 to `11`. Otherwise, 160 s after the last I2C transaction the charger resets ICHG to 10 mA.
2. **Set the charge current:** `ICHG_CTRL` (0x4). Above 35 mA the formula is ICHG = 40 + (code - 31) × 10 mA. 300 mA is code 57 (0x39). Keep ICHG at or below 1C for the cell (300 mA suits cells of 300 mAh and up).
3. **Optional:** unmask charge-status interrupts in `CHARGECTRL1` (0x6) bit 2 so `CHG_INT` fires on charge start and done.
4. **Ship mode from firmware:** write `EN_RST_SHIP` = `10` in `SHIP_RST` (0x9). The device wakes on a button press or on USB plug-in.

## User behaviour of the button (SW2, or the rear button on J7)

| Action | Result |
|---|---|
| Press 0.3 s or more while running | `CHG_INT` pulse (WAKE1); firmware treats it as the user button |
| Hold 2 to 3 s while running | `CHG_INT` pulse (WAKE2); firmware: turn off or switch mode |
| Hold about 10 s | Ship mode: everything off, about 3 µA drain |
| Press for about 2 s while in ship mode | Wakes up and powers the board again |
| Plug in USB | Wakes up from ship mode |

## Bring-up and test

| Check | Where | Expected |
|---|---|---|
| SYS on USB, no battery | TP2 (`VSYS`) | about 4.5 V |
| Battery voltage | TP3 (`VBAT`) | cell voltage |
| I2C | scan | 0x6A responds |
| Charging | TP3, ammeter at JP1 | current steps up to ICHG after firmware sets it |
| Interrupt | TP15 (`CHG_INT`) | idle high, short low pulses on events |

## Risks and rev B ideas

- If firmware never disables the watchdog, charging silently drops to 10 mA after about 3 minutes. That is the most likely "it charges slowly" bug.
- 300 mA through a linear charger with a 5 V input and a 3.7 V cell dissipates about 0.4 W in a chip-scale package. Thermal regulation will throttle it in a closed enclosure. That is safe, just slower.
