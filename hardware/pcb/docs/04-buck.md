# 4. 3.3 V buck (TPS62840)

## What it does

U2 steps `VSYS` (4.5 V on USB, about the cell voltage on battery) down to `3V3` for the whole board. It is always on whenever `VSYS` is present. Its 60 nA quiescent current keeps it from mattering in the sleep budget.

## Parts

<!-- gen:parts 3V3 buck -->
| Ref | Value | Footprint | MPN | LCSC | JLC | Position X, Z, rot |
|---|---|---|---|---|---|---|
| U2 | TPS62840DLC | `Texas_VSON-HR-8_1.5x2mm_P0.5mm` | TPS62840DLCR | C2071859 | E | 68.0, 17.5, 180° |
| C6 | 4u7 10V | `C_0603_1608Metric` | CL10A475KO8NNNC | C19666 | B | 64.8, 17.5, 90° |
| L1 | 2u2 | `L_Murata_DFE201610P` | DFE201610E-2R2M=P2 | C337891 | E | 71.6, 17.5, 270° |
| C7 | 10u 6V3 | `C_0603_1608Metric` | CL10A106KP8NNNC | C19702 | B | 74.3, 17.5, 90° |
| R4 | 267k 1% | `R_0402_1005Metric` | AC0402FR-07267KL | C226380 | E | 68.0, 20.5, 0° |
<!-- /gen -->

## Pin map

<!-- gen:pins 3V3 buck -->
**U2 TPS62840DLC**

| Pad | Pin | Net |
|---|---|---|
| 1 | GND | `GND` |
| 2 | VIN | `VSYS` |
| 3 | MODE | `GND` |
| 4 | EN | `VSYS` |
| 5 | VSET | `BUCK_VSET` |
| 6 | STOP | `GND` |
| 7 | SW | `BUCK_SW` |
| 8 | VOS | `3V3` |
<!-- /gen -->

## Connections to other subsystems

<!-- gen:links 3V3 buck -->
| Net | Here | Also in | Test point |
|---|---|---|---|
| `3V3` | U2.8, L1.2, C7.1 | Charger, E-paper, Headlights and buttons, MCU, Sensors | TP4 |
| `VSYS` | U2.2, U2.4, C6.1 | Charger | TP2 |
<!-- /gen -->

## Design notes

- **Output voltage:** R4 sets it, and the chip reads R4 once at start-up. 267 kΩ, 1 % (E96) selects 3.3 V on the TPS62840DLC. The neighbouring setting, 102 kΩ, gives 3.2 V, so a wrong value is easy to spot on a meter. The datasheet asks for 1 % tolerance.
- **Pin straps:**
  - `EN` is tied to `VIN`, so the converter is always on.
  - `MODE` is tied to `GND` for automatic power-save mode, the lowest-current setting.
  - `STOP` is tied to `GND` for normal switching.
- **Components:** these match the datasheet's typical application:

| Part | Value | Why |
|---|---|---|
| C6 | 4.7 µF 0603 at VIN | datasheet input cap |
| L1 | 2.2 µH, 2016 size (Murata DFE201610E) | datasheet inductor; rated well above the 750 mA limit |
| C7 | 10 µF 0603 at VOS | datasheet output cap; the rest of the board adds about 12 µF more (C8, C9, C14 and the sensor caps) |

- **Low-battery behaviour:** below about 3.4 V in, the converter runs at 100 % duty cycle (120 nA quiescent) and `3V3` follows the battery down. The ESP32-C6 and the sensors work down to about 3.0 V, and the BQ25180 disconnects the battery at 3.0 V. So the board fades gracefully, but expect slightly lower Wi-Fi output power near empty.
- **Layout:** the switching loop (C6, U2, L1, C7) is hand-routed and locked on the top layer. GND returns straight down to the In1 plane through vias next to each pad. `3V3` feeds the In2 plane through a via next to C7.
- **Downstream rails:** each has its own way to isolate it.

| Rail | Feeds | Isolate with |
|---|---|---|
| `3V3` | plane, pull-ups, U8 input | none |
| `3V3_MCU` | ESP32 | JP2 |
| `3V3_SENS` | accelerometer, temp sensor | JP3 |
| `3V3_EPD` | panel and its boost | U8 load switch |

## Bring-up and test

| Check | Where | Expected |
|---|---|---|
| Output | TP4 (`3V3`) | 3.27 to 3.33 V |
| Input | TP2 (`VSYS`) | 4.5 V on USB, cell voltage on battery |
| Ripple | TP4, short ground spring | tens of mV in power-save bursts at light load; that is normal |

If `3V3` reads 3.2 V, R4 is the wrong value or was misread at start-up.

## Risks and rev B ideas

- None known. If a rev B ever needs a lower rail (for example 3.0 V for lower ESP32 current), change only R4 (see the datasheet's Table 1).
