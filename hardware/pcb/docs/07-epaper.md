# 7. E-paper: panel power, boost and connector

## What it does

Drives the GDEY029T94 (2.9", 296 × 128, SSD1680 controller) through its 24-pin, 0.5 mm FPC. The board provides:

- a switched 3.3 V supply (`3V3_EPD`), off unless the ESP32 turns it on;
- the external parts of the SSD1680's boost converter and charge pump, which make the gate voltages (about +20 V and -20 V);
- the filter caps for each of the panel's internal rails;
- the 4-wire SPI connection.

## Parts

<!-- gen:parts E-paper -->
| Ref | Value | Footprint | MPN | LCSC | JLC | Position X, Z, rot |
|---|---|---|---|---|---|---|
| U8 | TPS22917DBVR | `SOT-23-6` | TPS22917DBVR | C2681320 | E | 71.0, 27.0, 0° |
| R11 | 100k | `R_0402_1005Metric` | 0402WGF1003TCE | C25741 | B | 71.0, 23.5, 0° |
| C14 | 1u | `C_0402_1005Metric` | CL05A105KA5NQNC | C52923 | B | 67.5, 27.0, 90° |
| C15 | 4u7 25V | `C_0805_2012Metric` | CL21A475KAQNNNE | C1779 | B | 75.0, 27.0, 90° |
| C16 | 1u 25V | `C_0603_1608Metric` | CL10A105KB8NNNC | C15849 | B | 78.0, 27.0, 90° |
| J5 | Panel FPC 24p 0.5mm (bottom contact) | `Hirose_FH12-24S-0.5SH_1x24-1MP_P0.50mm_Horizontal` | FH12-24S-0.5SH(55) | C202112 | E | 94.1, 26.9, 90° |
| Q2 | AO3400A | `SOT-23` | AO3400A | C20917 | B | 94.3, 15.8, 0° |
| L2 | 47u 0.5A | `L_Cenker_CKCS3015` | SLW3015S470MST | C206272 | E | 87.0, 15.7, 0° |
| R12 | 1M | `R_0402_1005Metric` | 0402WGF1004TCE | C26083 | B | 89.9, 15.8, 90° |
| R13 | 2R2 1% | `R_0603_1608Metric` | AC0603FR-072R2L | C144672 | E | 91.4, 15.8, 90° |
| C17 | 4u7 25V | `C_0805_2012Metric` | CL21A475KAQNNNE | C1779 | B | 80.3, 21.0, 90° |
| D2 | MBR0530 | `D_SOD-123` | B5819W SL | C8598 | B | 82.8, 21.5, 90° |
| D3 | MBR0530 | `D_SOD-123` | B5819W SL | C8598 | B | 82.8, 27.4, 90° |
| D4 | MBR0530 | `D_SOD-123` | B5819W SL | C8598 | B | 80.3, 27.4, 90° |
| C18 | 1u 25V | `C_0603_1608Metric` | CL10A105KB8NNNC | C15849 | B | 87.4, 37.6, 90° |
| C19 | 1u 25V | `C_0603_1608Metric` | CL10A105KB8NNNC | C15849 | B | 89.4, 37.6, 90° |
| C20 | 1u 25V | `C_0603_1608Metric` | CL10A105KB8NNNC | C15849 | B | 91.4, 37.6, 90° |
| C21 | 1u 25V | `C_0603_1608Metric` | CL10A105KB8NNNC | C15849 | B | 93.4, 37.6, 90° |
| C22 | 1u 25V | `C_0603_1608Metric` | CL10A105KB8NNNC | C15849 | B | 95.4, 37.6, 90° |
| C23 | 1u 25V | `C_0603_1608Metric` | CL10A105KB8NNNC | C15849 | B | 96.6, 41.5, 90° |
| C24 | 1u 25V | `C_0603_1608Metric` | CL10A105KB8NNNC | C15849 | B | 79.6, 32.8, 90° |
<!-- /gen -->

## Pin map

J5 pad n carries panel pin n. The table shows each pad's panel signal as "pin:name".

<!-- gen:pins E-paper -->
**U8 TPS22917DBVR**

| Pad | Pin | Net |
|---|---|---|
| 1 | VIN | `3V3` |
| 2 | GND | `GND` |
| 3 | ON | `EPD_PWR_EN` |
| 4 | CT | not connected |
| 5 | QOD | `3V3_EPD` |
| 6 | VOUT | `3V3_EPD` |

**J5 Panel FPC 24p 0.5mm (bottom contact)**

| Pad | Pin | Net |
|---|---|---|
| 1 | 1:NC | not connected |
| 2 | 2:GDR | `EPD_GDR` |
| 3 | 3:RESE | `EPD_RESE` |
| 4 | 4:NC | not connected |
| 5 | 5:VSH2 | `EPD_VSH2` |
| 6 | 6:TSCL | not connected |
| 7 | 7:TSDA | not connected |
| 8 | 8:BS1 | `GND` |
| 9 | 9:BUSY | `EPD_BUSY` |
| 10 | 10:RES# | `EPD_RST` |
| 11 | 11:D/C# | `EPD_DC` |
| 12 | 12:CS# | `EPD_CS` |
| 13 | 13:SCL | `EPD_SCK` |
| 14 | 14:SDA | `EPD_MOSI` |
| 15 | 15:VDDIO | `3V3_EPD` |
| 16 | 16:VCI | `3V3_EPD` |
| 17 | 17:VSS | `GND` |
| 18 | 18:VDD | `EPD_VDD` |
| 19 | 19:VPP | not connected |
| 20 | 20:VSH1 | `EPD_VSH1` |
| 21 | 21:VGH | `EPD_VGH` |
| 22 | 22:VSL | `EPD_VSL` |
| 23 | 23:VGL | `EPD_VGL` |
| 24 | 24:VCOM | `EPD_VCOM` |
| MP | MP | not connected |
<!-- /gen -->

## Connections to other subsystems

<!-- gen:links E-paper -->
| Net | Here | Also in | Test point |
|---|---|---|---|
| `3V3` | U8.1, C14.1 | 3V3 buck, Charger, Headlights and buttons, MCU, Sensors | TP4 |
| `EPD_BUSY` | J5.9 | MCU | TP16 |
| `EPD_CS` | J5.12 | MCU |  |
| `EPD_DC` | J5.11 | MCU |  |
| `EPD_MOSI` | J5.14 | MCU |  |
| `EPD_PWR_EN` | U8.3, R11.1 | MCU |  |
| `EPD_RST` | J5.10 | MCU |  |
| `EPD_SCK` | J5.13 | MCU |  |
<!-- /gen -->

## Panel power switch (U8, TPS22917)

- **Control:** `ON` is driven by `EPD_PWR_EN` (IO3). R11 (100 kΩ) pulls it to GND, so the panel stays off through reset, boot and deep sleep.
- **Quick discharge:** `QOD` is tied to `VOUT`, so the output is pulled down when the switch turns off. The panel's rails don't float half-charged.
- **Slow-start:** `CT` is unconnected, so the switch uses its fastest turn-on. The panel side has about 6 µF (C15 4.7 µF, C16 1 µF, plus the panel's own), which draws a short inrush from `3V3`. See Risks.
- **Caps:** C14 (1 µF) on the input, C15 and C16 on the output.

## Boost and charge pump

This follows the panel spec's reference circuit (section 12) and the SSD1680 datasheet.

```mermaid
flowchart LR
  V["3V3_EPD"] --> L2["L2 47 µH"] --> SW["EPD_SW"]
  SW --> Q2["Q2 AO3400A drain"]
  Q2 -->|source| RESE["EPD_RESE"] --> R13["R13 2.2 Ω"] --> G1["GND"]
  GDR["EPD_GDR (panel pin 2)"] --> Q2
  GDR --> R12["R12 1 MΩ to GND"]
  SW -->|D2| VGH["EPD_VGH +20 V"]
  SW --> C17["C17 4.7 µF"] --> PUMP["EPD_PUMP"]
  PUMP -->|D4 to GND| G2["GND"]
  PUMP -->|D3| VGL["EPD_VGL -20 V"]
```

- **The controller runs the boost:** the SSD1680 switches Q2 through `GDR` (panel pin 2) and senses its current on `RESE` (panel pin 3) across R13. R12 keeps Q2 off while the panel is unpowered.
- **Positive rail:** D2 rectifies the switch node into `VGH`.
- **Negative rail:** C17, D4 and D3 form a charge pump that mirrors the switch node into `VGL`.
- **Voltages (SSD1680 datasheet):**
  - Gate drive is two-level, up to 40 V peak to peak (about +20 V and -20 V).
  - `VSH1` and `VSH2` range from 2.4 to 17 V.
  - `VSL` ranges from -5 to -17 V.
- **Diodes:** B5819W (40 V Schottky, JLC Basic part) replaces the reference design's MBR0530 (30 V). Each diode blocks about 20 V.
- **Caps:**
  - The rail caps C18 to C24 are 1 µF, 0603, rated 50 V (C15849).
  - C17 holds about 20 V and is rated 25 V. Under that bias its 4.7 µF derates to roughly 1 to 2 µF, which is still plenty for the pump.

## Rail capacitors

| Ref | Net | Panel pin |
|---|---|---|
| C18 | `EPD_VDD` | 18 |
| C19 | `EPD_VSH1` | 20 |
| C20 | `EPD_VGH` | 21 |
| C21 | `EPD_VSL` | 22 |
| C22 | `EPD_VGL` | 23 |
| C23 | `EPD_VCOM` | 24 |
| C24 | `EPD_VSH2` | 5 |

## Connector and ribbon

- **J5 is a Hirose FH12-24S-0.5SH(55), bottom contact.** The ribbon makes an S-bend through the board slot, so the panel's contacts face the board. A top-contact FH12A would mate with the wrong side.
- **Pin 1:** the panel is mounted rotated 180° in the bus, so panel pin 1 is at the bottom (low Z) and lands on connector pad 1. The silk "1" marks that end.
- **Slot:** 1.4 mm wide, just past the glass edge. The connector opening sits 3.75 mm past the far edge of the slot, so the 6.2 mm stiffener lies flat with about 3.5 mm inside the connector.
- **Unused panel pins:** 1 and 4 (NC), 6 and 7 (TSCL and TSDA, the panel's internal temperature sensor bus) and 19 (VPP, for OTP programming only) are left open.
- **Interface:** `BS1` (pin 8) is tied to GND, which selects 4-wire SPI with a separate D/C line.

## Firmware

**Power-up sequence**
1. Before turning the panel on, set all panel pins (MOSI, SCK, CS, DC, RST) low or high-impedance. Otherwise the ESP32 back-powers the panel through its I/O pins.
2. Set `EPD_PWR_EN` (IO3) high. Wait about 10 ms.
3. Pulse `EPD_RST` low for about 10 ms. Wait for `EPD_BUSY` to go low.
4. Initialize and refresh as usual. `EPD_BUSY` is high while the panel is working.

**Power-down sequence**
1. Send deep sleep (command 0x10, data 0x01).
2. Set all panel pins low.
3. Set `EPD_PWR_EN` low. QOD discharges the rail.

**Notes**
- The panel keeps its image with no power at all, so cut power between refreshes. Deep sleep alone still draws about 1 µA plus leakage.
- If the ESP32 resets when the panel turns on (see Risks), turn the panel on before starting Wi-Fi, not during a Wi-Fi transmit.

## Bring-up and test

| Check | Where | Expected |
|---|---|---|
| Panel off | TP5 (`3V3_EPD`) | 0 V after boot |
| Panel on | TP5 | 3.3 V when IO3 is high |
| Busy line | TP16 (`EPD_BUSY`) | toggles high during refresh |
| Gate rails (scope) | C20 (`VGH`), C22 (`VGL`) | about +20 V and -20 V during refresh, decaying after |
| Boost switching | Q2 drain (`EPD_SW`) | bursts during refresh only |

## Risks and rev B ideas

- **Inrush at panel turn-on:** about 6 µF charging through the load switch with no slow-start can dip `3V3` for a few µs. If that ever resets the ESP32, the quick fixes are firmware ordering (above) or a 1 to 10 nF capacitor from U8 pin 4 (`CT`) to GND as a bodge. Rev B: add that capacitor footprint.
- **L2 saturation:** L2 (Sunltech SLW3015S470MST) saturates at 370 mA. The SSD1680 datasheet doesn't give the boost's peak current. If refreshes are faint or incomplete, or L2 runs hot, try a larger 47 µH part (4 × 4 mm, rated 0.5 A or more) on rev B.
- **Contact type:** if the panel shows nothing at all, check the ribbon is fully seated with the contacts down (toward the board) before suspecting the circuit.
