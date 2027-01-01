# Testing

How each rev A board is tested, from first power to a unit handed to a friend, and what each test proves. The goal is that every part and every net on the board is covered by at least one test, or is listed under [Not covered](#not-covered) with a reason.

The step-by-step bring-up for the first board is in [hardware/pcb/docs/09-bringup.md](../hardware/pcb/docs/09-bringup.md). This doc sits above it: what's tested, when, how, and on which boards.

## Test stages

| Stage | When | Boards | Who runs it | Firmware |
|---|---|---|---|---|
| **T0 Bring-up** | Board 1 arrives | Board 1 (board 2 if board 1 has a fault) | B, with meter and scope | Test builds, CLI at dev level |
| **T1 Board test** | Before any wires are soldered | All 10 | B, with meter | `test` CLI group, then provisioning |
| **T2 Assembly test** | After wiring and closing the shell | All 10 | B, no tools | Release build, CLI at diag level |
| **T3 Burn-in** | Before handing over | All 10 | Unattended | Release build |
| **T4 Field diag** | A friend reports a problem | One unit | B, over USB | Release build, `unlock` to diag |

T1 is the one that matters most: it runs while every test point is still easy to reach and before an hour of hand wiring goes in.

## How a test checks something

| Code | Method | Proves |
|---|---|---|
| **A** | Automated: the firmware checks it and prints PASS or FAIL | The value is in range, with no judgement needed |
| **I** | Interactive: the firmware asks you to do something (press, tap, plug in) and checks that it saw it | The input path, end to end |
| **V** | Visual: you look and confirm | Things the MCU can't sense (LED colors, the image) |
| **M** | Measured with a meter | Voltages and currents at test points |
| **S** | Scope | Waveforms and transients (board 1 only) |
| **D** | Design review only | Covered by the schematic and layout review, not tested per board |

## Test points

| TP | Net | TP | Net | TP | Net |
|---|---|---|---|---|---|
| 1 | `VBUS` | 7 | `USB_DP` | 13 | `I2C_SDA` |
| 2 | `VSYS` | 8 | `USB_DN` | 14 | `I2C_SCL` |
| 3 | `VBAT` | 9 | `UART_TX` | 15 | `CHG_INT` |
| 4 | `3V3` | 10 | `UART_RX` | 16 | `EPD_BUSY` |
| 5 | `3V3_EPD` | 11 | `ESP_EN` | 17 | `BAT_P` |
| 6 | `GND` | 12 | `BTN_BOOT` | 18 | `GND` |

## Tests

Each test has an ID that the coverage tables and the firmware use. Stage columns say where it runs. "Pass" is what counts as passing.

### P: Power

| ID | Test | How | T0 | T1 | T2 | Pass |
|---|---|---|---|---|---|---|
| P1 | No shorts before power | M: resistance from TP1, TP2, TP3, TP4, TP5 to TP6 | x | x | | All above about 1 kΩ |
| P2 | USB input | M: TP1, supply current limited to 200 mA | x | x | | 4.75 to 5.25 V, under 50 mA unflashed |
| P3 | Charger system rail | M: TP2 | x | x | | About 4.5 V on USB |
| P4 | 3V3 buck | M: TP4 | x | x | | 3.27 to 3.33 V |
| P5 | 3V3 ripple and load step | S: TP4 during Wi-Fi TX and panel turn-on | x | | | No dip below 3.0 V |
| P6 | MCU and sensor rails | M: both sides of JP2 and JP3 | x | x | | Same as TP4 within 10 mV |
| P7 | Panel switch | A: drive IO3, check the panel responds (E2). M: TP5 on and off | x | x | | 0 V off, 3.3 V on, back to 0 V within a few ms |
| P8 | Battery path | M: TP17 and TP3 with a cell, no USB | x | x | | Both equal cell voltage, board boots |

### U: USB, UART, MCU

| ID | Test | How | T0 | T1 | T2 | Pass |
|---|---|---|---|---|---|---|
| U1 | USB enumerates | A: host sees the serial port; `esptool.py flash_id` | x | x | x | Port appears, 4 MB flash |
| U2 | Chip identity | A: `esptool.py chip_id`, read MAC, chip revision | x | x | | ESP32-C6, BASE MAC recorded |
| U3 | eFuses untouched | A: `espefuse.py summary` | x | x | | No security eFuses burned |
| U4 | UART console | M: USB-serial adapter on TP9 and TP10, 115200 | x | | | Boot log on TX, CLI answers on RX |
| U5 | Reset line | I: short TP11 to GND | x | | | Board resets |
| U6 | Download mode | I: hold BOOT (SW1), reset | x | | | esptool connects |
| U7 | Strapping pins | A: read IO8 and IO9 at runtime | x | x | | Both high |
| U8 | Both USB inputs | M + U1 through J1 and through J2 | x | | | Both work (T1 tests the one you wire) |

### I: I2C bus

| ID | Test | How | T0 | T1 | T2 | Pass |
|---|---|---|---|---|---|---|
| I1 | Bus idle | A: read SDA and SCL as inputs before init | x | x | | Both high (pull-ups R8, R9 present) |
| I2 | Inventory | A: scan 0x08 to 0x77 | x | x | x | Exactly 0x19, 0x36, 0x48, 0x6A. Anything missing or extra fails |
| I3 | Identity registers | A: read each part's ID | x | x | x | LIS2DW12 `WHO_AM_I` (0x0F) = 0x44. MAX17048 `VERSION` (0x08) = 0x001x. TMP1075 `DIE_ID` (0x0F) = 0x7500. BQ25180 `MASK_ID` (0x0C): matches board 1 |
| I4 | Bus at speed | A: 1000 back-to-back ID reads at 400 kHz | x | x | | No NAKs or timeouts |
| I5 | Edges | S: SDA and SCL rise time at 400 kHz | x | | | Under 300 ns |

### C: Charger and button

| ID | Test | How | T0 | T1 | T2 | Pass |
|---|---|---|---|---|---|---|
| C1 | Charger status, no battery | A: watchdog off, read `STAT0` | x | x | | Reports no battery or not charging, no faults |
| C2 | NTC | A: read TS status | x | x | x | TS normal at room temperature (RT1 present, not open or shorted) |
| C3 | Charging | A + M: set ICHG to 300 mA, cell at 3.6 to 4.0 V | x | x | x | Status says charging. Current into the cell 250 to 350 mA (meter in series with the cell) |
| C4 | Charge interrupt | I: plug and unplug USB | x | x | | Firmware sees `CHG_INT` (IO1) pulse each time |
| C5 | Button press | I: press SW2 (T1) or the rear button (T2) | x | x | x | Firmware sees the press (charger flag plus `CHG_INT`) |
| C6 | Hardware off and on | I: hold the button about 10 s, then press about 2 s | x | x | x | Off (TP2 about 0 V on battery), then back on |
| C7 | Charge termination | M: let one cell charge full | x | | | Stops at about 4.2 V, status says done |
| C8 | Input current limit | M: load VSYS on USB | x | | | Limits at the programmed value |

### B: Battery and gauge

| ID | Test | How | T0 | T1 | T2 | Pass |
|---|---|---|---|---|---|---|
| B1 | Gauge voltage | A + M: `VCELL` against a meter on TP3 | x | x | | Within 20 mV |
| B2 | Gauge state of charge | A: read `SOC` after quick-start | x | x | x | 0 to 100%, matches the cell voltage roughly |
| B3 | Gauge alert | I: set `ATHD` above the cell voltage | x | x | | Firmware sees `SENS_ALERT` (IO2) go low. Clear it after |
| B4 | Protection FETs on | M: P8 | x | x | | VBAT equals cell voltage (DW01 and Q1 conducting) |
| B5 | Protection trips | M: bench supply in place of the cell, lower to 2.3 V; short-circuit with a current-limited supply | x | | | Cuts off at about 2.4 V, recovers on charge |
| B6 | Cell polarity | V: check the lead colors against the silk before plugging in | x | x | | Pin 1 is + |

### S: Sensors

| ID | Test | How | T0 | T1 | T2 | Pass |
|---|---|---|---|---|---|---|
| S1 | Accelerometer reading | A: board flat, read X, Y, Z | x | x | x | Magnitude 0.9 to 1.1 g |
| S2 | Accelerometer self-test | A: built-in electrostatic self-test | x | x | | Each axis changes by the datasheet range (about 70 to 1500 mg) |
| S3 | Accelerometer interrupt | I: tap the board | x | x | x | Firmware sees `ACC_INT1` (IO0) |
| S4 | Temperature | A: TMP1075 reading | x | x | x | 15 to 35 °C on the bench, within 3 °C of room |
| S5 | Temperature alert | I: set the TMP1075 high limit below room temperature | x | x | | Firmware sees `SENS_ALERT` (IO2) go low. Restore after |

### E: E-paper

| ID | Test | How | T0 | T1 | T2 | Pass |
|---|---|---|---|---|---|---|
| E1 | Panel absent | A: panel switch on, reset, wait for BUSY | x | x | | BUSY stays low (no panel, no false reads) |
| E2 | Panel talks | A: reset, send software reset (0x12), watch BUSY | x | x | x | BUSY goes high then low within 100 ms. Proves RST, BUSY, CS, DC, SCK, MOSI and panel power |
| E3 | Full refresh | A + V: full refresh, timed | x | x | x | BUSY high for 1 to 4 s. Image is clean |
| E4 | Test patterns | V: all black, all white, checkerboard, 1-pixel border, stripes | x | x | x | No missing rows, columns or speckles; border reaches all four edges |
| E5 | Partial refresh | A + V: partial update, timed | x | x | x | Under 1 s, no ghosting beyond the proto's |
| E6 | Boost voltages | S: C20 (`VGH`) and C22 (`VGL`) during refresh | x | | | About +20 V and -20 V |
| E7 | 3V3 at panel turn-on | S: TP4 | x | | | Stays above 3.0 V |
| E8 | Panel power-off | M: TP5 after the panel is turned off | x | x | | 0 V within a few ms (QOD discharge) |

### L: Headlights and buttons

The three LED lines each drive both headlights, and the LEDs are common anode (GPIO low is on). The MCU can't sense the LEDs, so these are visual.

| ID | Test | How | T0 | T1 | T2 | Pass |
|---|---|---|---|---|---|---|
| L1 | Each color | V: red, green, blue, one at a time, 1 s each | x | x | x | Both headlights show the color, nothing else lit |
| L2 | Mixed | V: white (all three), then all off | x | x | x | Both look white, then fully off |
| L3 | Brightness match | V: both headlights side by side | | | x | Similar brightness, visible through the shell |
| L4 | Bench headlights | V: a test LED harness on J6 before the real wires go in | | x | | Same as L1 |
| L5 | BOOT button | I: press SW1 | x | x | | Firmware sees IO9 go low |
| L6 | Spare button input | A: read IO4 | x | x | | High (R20 present, J8 open) |

### R: Radio

| ID | Test | How | T0 | T1 | T2 | Pass |
|---|---|---|---|---|---|---|
| R1 | Wi-Fi scan | A: scan, count networks, best RSSI of your home AP | x | x | x | Sees your AP. RSSI within 6 dB of the proto at the same spot |
| R2 | Connect and fetch | A: join, fetch arrivals | x | x | x | Arrivals shown |
| R3 | RSSI in the shell | A: R1 again after closing the shell | | | x | No more than 6 dB worse than the bare board |

### F: Flash and provisioning

| ID | Test | How | T0 | T1 | T2 | Pass |
|---|---|---|---|---|---|---|
| F1 | Flash erase and program | A: `flash.sh --erase` with the revA build | x | x | | Verifies |
| F2 | Partition table | A: `flash partitions` | x | x | | Matches [FLASH.md](FLASH.md) |
| F3 | Provision | A: `provision.sh --board revA` | x | x | | Writes `factory`, adds the unit to `units.csv` |
| F4 | Factory data | A: `flash factory`, boot log | x | x | x | Board `revA`, all keys set, no board mismatch |
| F5 | Settings survive reset | A: set a config value, reset, read it | x | x | | Same value |
| F6 | Factory reset | I: setup reset path | x | | x | Wi-Fi and stop cleared, `factory` intact |
| F7 | Core dump path | A: dev-only `system crash`, then `flash coredump` | x | | | Dump found and decodes on the host |
| F8 | Release lock | A: release build, `system info` | | | x | CLI at user level, `unlock` works |

### Z: Sleep and wake

| ID | Test | How | T0 | T1 | T2 | Pass |
|---|---|---|---|---|---|---|
| Z1 | Sleep current | M: µA meter in series with the cell (see [fixtures](#fixtures)) | x | x | | 15 to 20 µA. Over 40 µA fails |
| Z2 | Sleep current split | M: JP2 (MCU) and JP3 (sensors) lifted | x | | | Find the hog if Z1 fails |
| Z3 | Wake on tap | I: tap in deep sleep | x | x | x | Wakes (IO0) |
| Z4 | Wake on USB | I: plug USB in deep sleep | x | x | x | Wakes (IO1) |
| Z5 | Wake on alert | I: B3 setup, then sleep | x | | | Wakes (IO2) |
| Z6 | Wake on button | I: press the button in deep sleep | x | x | x | Wakes (IO1, via the charger) |

### M: Mechanical and assembly (T2 only)

| ID | Test | How | Pass |
|---|---|---|---|
| M1 | Wiring | V: USB, headlight and button wires routed clear of the panel and screw posts | No pinched wires |
| M2 | USB-C | I: plug a cable in both orientations | Charges both ways |
| M3 | Panel ribbon | V: seated and latched, no crease | E3 passes in the shell |
| M4 | Rear button | I: press from outside | Clicks, C5 passes |
| M5 | Shake | I: shake the closed unit | Wakes, no rattles |

### N: Burn-in (T3)

| ID | Test | How | Pass |
|---|---|---|---|
| N1 | 48 h on battery | Leave running on Wi-Fi with normal fetches | No resets, `flash coredump` empty, no fault count |
| N2 | Battery drain | `SOC` before and after N1 | Matches the battery life estimate within 25% |
| N3 | Charge from low | Charge back to full | Finishes, temperature stays under 45 °C |

## Coverage by part

Every placed part and what tests it. Passives are covered by the test that would fail if they were missing, open or the wrong value.

| Ref | Part | Covered by | Notes |
|---|---|---|---|
| J1, J2 | USB wire pads | P2, U1, U8 | Each unit only uses one; T0 tests both |
| D1 | USBLC6 ESD | P1, U1 | Shorts only. ESD clamping: D |
| U1 | BQ25180 charger | I2, I3, C1 to C8 | |
| C1, C2, C3 | Charger caps | P2, P3, C3 | Missing caps show as instability on P5 |
| RT1 | NTC | C2 | Value: D (C2 only proves it's in range) |
| SW2 | Button | C5, C6 | |
| R1 | `CHG_INT` pull-up | C4 | |
| J3 | Battery connector | P8, B6 | |
| U4, Q1 | DW01A, FS8205A | B4, B5 | Trip points on board 1 only |
| R2, R3, C4 | Protection passives | B4, B5 | |
| JP1, JP2, JP3 | Current jumpers | P6, P8, Z1, Z2 | |
| U3 | MAX17048 gauge | I2, I3, B1 to B3 | |
| C5 | Gauge cap | B1 | |
| U2 | TPS62840 buck | P4, P5 | |
| C6, C7, L1 | Buck parts | P4, P5, Z1 | |
| R4 | Buck VSET | P4 | Wrong value shows as the wrong 3V3 |
| U5 | ESP32-C6-MINI-1 | U1 to U7, R1 to R3, F1 | |
| C8, C9, R5, C10 | MCU supply and EN | U1, U5, P6 | |
| R6, R7 | Strap pull-ups | U6, U7 | |
| SW1 | BOOT button | L5, U6 | |
| R8, R9 | I2C pull-ups | I1, I5 | |
| R10 | `SENS_ALERT` pull-up | B3, S5 | |
| U6 | LIS2DW12 | I2, I3, S1 to S3, Z3 | |
| C11, C12 | Accel caps | S2 | |
| U7 | TMP1075 | I2, I3, S4, S5 | |
| C13 | Temp sensor cap | S4 | |
| U8 | TPS22917 panel switch | P7, E8 | |
| R11 | Switch pull-down | P7, Z1 | Missing: panel on during sleep, Z1 fails |
| C14, C15, C16 | Panel supply caps | E7 | |
| J5 | Panel FPC | E2, E3, E4, M3 | |
| Q2, L2, R12, R13 | Panel boost | E3, E6 | |
| C17, D2, D3, D4 | Panel charge pump | E3, E6 | |
| C18 to C24 | Panel rails | E3, E4 | |
| J6 | Headlight pads | L1, L4 | |
| R14 to R19 | LED resistors | L1, L2, L3 | |
| J7 | Rear button pads | C5, M4 | |
| J8, R20 | Spare button | L6 | |
| TP1 to TP18 | Test points | Used by P, U, I tests | |

## Coverage by net

Every net on the board. Nets checked only by the part tests above are marked with the test that would fail if the net were open or shorted.

| Net | Pins | Covered by | | Net | Pins | Covered by |
|---|---|---|---|---|---|---|
| `VBUS` | 6 | P1, P2 | | `EPD_PWR_EN` | 3 | P7 |
| `VSYS` | 6 | P1, P3 | | `EPD_MOSI` | 2 | E2 |
| `VBAT` | 7 | P1, P8, B1 | | `EPD_SCK` | 2 | E2 |
| `BAT_P` | 4 | P8 | | `EPD_CS` | 2 | E2 |
| `BAT_NEG` | 5 | B4 | | `EPD_DC` | 2 | E2 |
| `FET_D` | 2 | B4 | | `EPD_RST` | 2 | E2 |
| `DSG_GATE`, `CHG_GATE` | 2 each | B4, B5 | | `EPD_BUSY` | 3 | E1, E2 |
| `DW01_VCC`, `DW01_CS` | 3, 2 | B4, B5 | | `EPD_GDR`, `EPD_RESE` | 3 each | E3, E6 |
| `3V3` | 15 | P4 | | `EPD_SW`, `EPD_PUMP` | 4, 3 | E3, E6 |
| `3V3_MCU` | 7 | P6, U1 | | `EPD_VGH`, `EPD_VGL` | 3 each | E3, E6 |
| `3V3_SENS` | 9 | P6, I3 | | `EPD_VDD`, `EPD_VSH1`, `EPD_VSH2`, `EPD_VSL`, `EPD_VCOM` | 2 each | E3, E4 |
| `3V3_EPD` | 8 | P7, E2 | | `LED_R`, `LED_G`, `LED_B` | 3 each | L1 |
| `BUCK_SW`, `BUCK_VSET` | 2 each | P4 | | `HL1_R/G/B`, `HL2_R/G/B` | 2 each | L1 (one LED at a time) |
| `USB_DP`, `USB_DN` | 6 each | U1 | | `BTN2` | 3 | L6 |
| `UART_TX`, `UART_RX` | 2 each | U4 | | `BTN_BOOT` | 4 | L5, U6 |
| `ESP_EN` | 4 | U5 | | `ESP_IO8` | 2 | U7 |
| `I2C_SDA`, `I2C_SCL` | 7 each | I1 to I4 | | `ACC_INT1` | 2 | S3, Z3 |
| `CHG_INT` | 4 | C4, C5 | | `SENS_ALERT` | 4 | B3, S5 (each source alone) |
| `CHG_TS` | 4 | C2, C5, C6 | | `GND` | 81 | Everything; see below |

59 nets, all covered.

## Not covered

What no per-board test can catch, and why that's acceptable.

- **Individual GND pads under U1, U3, U5, U6.** A part with one open ground among several still works. X-ray from JLC is the only check (T0 item in 09-bringup).
- **ESD protection (D1).** Needs an ESD gun. Design review only.
- **Protection trip points (U4, Q1).** Tested on board 1 only (B5). Same parts and values on all boards.
- **NTC value accuracy (RT1).** C2 shows it's in range, not that it's 10 kΩ. Only matters for charging limits at hot and cold, which the units won't see indoors.
- **Panel boost margins.** Scoped on board 1 only (E6). Other boards are judged by image quality and refresh time.
- **Unused panel pins (TSCL, TSDA, VPP, BS1).** BS1 tied low is proved by 4-wire SPI working (E2). The rest are not connected.
- **Antenna efficiency.** R1 compares against the proto, not a calibrated reference. Fine for indoor use.
- **The spare button path (J8).** Only the pull-up is tested; nothing is fitted.

## Fixtures

- **Battery current adapter.** A short JST PH 2-pin male-to-female lead with the + wire broken out to two banana plugs. A meter in series reads charge current (C3) and sleep current (Z1) on every board without lifting JP1.
- **Test LED harness.** Two common-anode RGB LEDs on an 8-pin header that plugs onto J6, so L1 runs in T1 before the real headlight wires are soldered.
- **Test cell.** One cell kept at about 3.8 V for T1, so every board sees the same battery.
- **Bench supply.** 5 V, 200 mA limit for first power (P2). Variable 2 to 4.2 V for B5 on board 1.

## Firmware needed

What has to exist before T1 can run. The proto drivers (ADXL362) don't carry over.

- **Rev A board port:** `CONFIG_MUNINK_BOARD="revA"`, pin map, I2C bus at 400 kHz.
- **Drivers:** BQ25180, MAX17048, LIS2DW12, TMP1075. Each with an ID read and a self-test hook.
- **`test` CLI group (diag level):** one command per test ID (`test i2`, `test s2`, ...), and `test all` that runs the automated and interactive tests in order and prints one PASS or FAIL line each, then a summary line.
- **`scripts/test_unit.sh`:** runs `test all` over USB, saves the log to `firmware/factory/logs/<mac>.txt` (gitignored) and adds the result to the unit's row in `units.csv`.
- **Dev-only `system crash`** for F7.

## Per-board record

Kept in `firmware/factory/units.csv` (gitignored) next to the provisioning data:

- BASE MAC, board number (from the barcode, if any), date
- `3V3` reading (P4), sleep current (Z1), Wi-Fi RSSI (R1)
- T1, T2 and T3 results, and the log file name
- Any rework, and what it fixed
