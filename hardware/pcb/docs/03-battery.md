# 3. Battery: connector, protection and fuel gauge

## What it does

- **J3** connects a single-cell LiPo with a JST PH 2-pin plug.
- **U4 (DW01A) + Q1 (8205A dual MOSFET)** disconnect the cell's negative terminal on overcharge, overdischarge, overcurrent or a short.
- **U3 (MAX17048)** reports state of charge and cell voltage over I2C, with no sense resistor.
- **JP1** is a 0 Ω link in the cell's positive lead so total battery current can be measured.

## Parts

<!-- gen:parts Battery -->
| Ref | Value | Footprint | MPN | LCSC | JLC | Position X, Z, rot |
|---|---|---|---|---|---|---|
| J3 | LiPo (JST PH2) | `JST_PH_B2B-PH-SM4-TB_1x02-1MP_P2.00mm_Vertical` | B2B-PH-SM4-TB(LF)(SN) | C160352 | E | 31.0, 5.6, 0° |
| U4 | DW01A | `SOT-23-6` | DW01A | C351410 | E | 25.0, 14.5, 0° |
| Q1 | FS8205A | `TSSOP-8_4.4x3mm_P0.65mm` | 8205A | C5148694 | E | 32.5, 14.5, 0° |
| R2 | 100 | `R_0402_1005Metric` | 0402WGF1000TCE | C25076 | B | 21.0, 14.5, 90° |
| C4 | 100n | `C_0402_1005Metric` | CL05B104KO5NNNC | C1525 | B | 28.5, 18.0, 0° |
| R3 | 1k | `R_0402_1005Metric` | 0402WGF1001TCE | C11702 | B | 25.0, 11.5, 0° |
| JP1 | 0R (I_BAT) | `R_0805_2012Metric` | 0805W8F0000T5E | C17477 | B | 38.0, 13.0, 90° |
| U3 | MAX17048 | `DFN-8-1EP_2x2mm_P0.5mm_EP0.7x1.3mm` | MAX17048G+T10 | C2682616 | E | 40.5, 18.5, 0° |
| C5 | 100n | `C_0402_1005Metric` | CL05B104KO5NNNC | C1525 | B | 37.5, 18.5, 90° |
<!-- /gen -->

## Pin map

<!-- gen:pins Battery -->
**U4 DW01A**

| Pad | Pin | Net |
|---|---|---|
| 1 | OD | `DSG_GATE` |
| 2 | CS | `DW01_CS` |
| 3 | OC | `CHG_GATE` |
| 4 | TD | not connected |
| 5 | VCC | `DW01_VCC` |
| 6 | GND | `BAT_NEG` |

**Q1 FS8205A**

| Pad | Pin | Net |
|---|---|---|
| 1 | D | `FET_D` |
| 2 | S1 | `BAT_NEG` |
| 3 | S1 | `BAT_NEG` |
| 4 | G1 | `DSG_GATE` |
| 5 | G2 | `CHG_GATE` |
| 6 | S2 | `GND` |
| 7 | S2 | `GND` |
| 8 | D | `FET_D` |

**U3 MAX17048**

| Pad | Pin | Net |
|---|---|---|
| 1 | CTG | `GND` |
| 2 | CELL | `VBAT` |
| 3 | VDD | `VBAT` |
| 4 | GND | `GND` |
| 5 | ~{ALRT} | `SENS_ALERT` |
| 6 | QSTRT | `GND` |
| 7 | SCL | `I2C_SCL` |
| 8 | SDA | `I2C_SDA` |
| 9 | EP | `GND` |
<!-- /gen -->

## Connections to other subsystems

<!-- gen:links Battery -->
| Net | Here | Also in | Test point |
|---|---|---|---|
| `I2C_SCL` | U3.7 | Charger, MCU, Sensors | TP14 |
| `I2C_SDA` | U3.8 | Charger, MCU, Sensors | TP13 |
| `SENS_ALERT` | U3.5 | MCU, Sensors |  |
| `VBAT` | JP1.2, U3.2, U3.3, C5.1 | Charger | TP3 |
<!-- /gen -->

## How the protection is wired

```mermaid
flowchart LR
  CP["Cell +"] --- BATP["BAT_P (J3.1)"] -->|JP1| VBAT["VBAT to charger and gauge"]
  CN["Cell -"] --- BATN["BAT_NEG (J3.2)"]
  BATN --- S1["Q1 FET 1 source"]
  S1 -.->|"gate: OD (discharge)"| D["FET_D (shared drain)"]
  D -.->|"gate: OC (charge)"| S2["Q1 FET 2 source"]
  S2 --- GND["GND (system ground)"]
```

- **The protection sits in the negative leg.** `BAT_NEG` (the cell's minus) and `GND` (everything else) are different nets. They are only connected through the two FETs in Q1.
- **U4 is referenced to `BAT_NEG`.** Its supply is filtered by R2 (100 Ω from `BAT_P`) and C4 (100 nF to `BAT_NEG`).
- **Current sensing:** U4's CS pin watches the voltage across both FETs through R3 (1 kΩ to `GND`).
- **Gate drive:** OD drives the discharge FET (G1) and OC drives the charge FET (G2). TD is a test pin and stays unconnected.
- **Thresholds:** these vary by DW01A vendor. Typical values:

| Condition | Typical trip |
|---|---|
| Overcharge | about 4.3 V |
| Overdischarge | about 2.4 V |
| Overcurrent | about 150 mV across both FETs, about 3 A with this 8205A |

## Layers of battery protection

| Layer | Trips at | Notes |
|---|---|---|
| Firmware | about 3.4 V | stop Wi-Fi and refreshes, show "charge me", go to ship mode |
| BQ25180 BUVLO | 3.0 V | charger disconnects `VSYS` from the battery |
| BQ25180 discharge limit | 1 A | |
| DW01A | about 2.4 V or about 3 A | last resort, also protects against a shorted board |
| Cell's own protection board | | Adafruit packs include one; this board doesn't depend on it |

## Battery connector and polarity

- **Pinout:** J3 follows the Adafruit and SparkFun JST PH convention: pad 1 is + (red), pad 2 is - (black). The silk reads "+ -".
- **Check other brands:** many cheap packs are wired the other way. Check before plugging in. A reversed cell goes straight across the protection FETs and the charger.
- **Connector type:** vertical (top-entry) SMD shrouded header. The plug goes in from the cover side.

## Fuel gauge (MAX17048)

- **Supply and measurement:** `CELL` and `VDD` are both on `VBAT`, so the gauge measures the cell after JP1 and before the protection FETs. C5 (100 nF) decouples it.
- **Unused pins:** `CTG` and `QSTRT` are tied to `GND`, as the datasheet asks when unused.
- **Alert:** `~ALRT` is open-drain on `SENS_ALERT`, shared with the TMP1075 (see [06-sensors.md](06-sensors.md)).
- **Address:** 0x36.

### Firmware

- **First boot:** the gauge needs a few minutes of normal use to converge. A quick-start (the `MODE` register, or pulsing QSTRT) is only useful right after the battery is connected.
- **Hibernate:** let the gauge hibernate (about 3 µA instead of about 23 µA) by keeping the default `HIBRT` thresholds. Don't force it awake.
- **Low-battery alert:** set `CONFIG.ATHD` to about 10 %. `SENS_ALERT` then wakes the ESP32 when the battery runs low.
- **Clearing the alert:** read the `STATUS` register, then clear `CONFIG.ALRT` to release the line.

## Bring-up and test

| Check | Where | Expected |
|---|---|---|
| Cell voltage | TP17 (`BAT_P`) to TP6 (`GND`) | cell voltage, 3.0 to 4.2 V |
| Protection on | `VBAT` (TP3) | equals `BAT_P`, and the board runs |
| Gauge | I2C 0x36, `VCELL` register | within about 20 mV of a meter on TP3 |
| Battery current | lift one end of JP1, ammeter across its pads | sleep: about 15 to 20 µA |

**Measurement tip:** when the protection has tripped (for example after a short), `GND` and `BAT_NEG` are no longer connected. Measure the cell at J3 itself. Plugging in USB normally releases the DW01A.

## Risks and rev B ideas

- The DW01A's 2.4 V overdischarge point is lower than ideal for cell life. Firmware and the BQ25180's 3.0 V lockout stop discharge well before that.
- **Part substitution:** the 8205A on this order (HXY, C5148694) replaced the original FS8205A because of stock. Same TSSOP-8 pinout (1, 8 drain; 2, 3 source 1; 4 gate 1; 5 gate 2; 6, 7 source 2). Check the first boards' gate pins if protection misbehaves.
