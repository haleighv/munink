# munink main board rev A: design documentation

One file per subsystem. Each one covers what the circuit does, the parts, the pin map, how it connects to the rest of the board, firmware notes, how to bring it up, and known risks.

| # | Subsystem | File |
|---|---|---|
| 1 | USB input | [01-usb-input.md](01-usb-input.md) |
| 2 | Charger (BQ25180) | [02-charger.md](02-charger.md) |
| 3 | Battery: connector, protection, fuel gauge | [03-battery.md](03-battery.md) |
| 4 | 3.3 V buck (TPS62840) | [04-buck.md](04-buck.md) |
| 5 | MCU (ESP32-C6-MINI-1) | [05-mcu.md](05-mcu.md) |
| 6 | Sensors (LIS2DW12, TMP1075) | [06-sensors.md](06-sensors.md) |
| 7 | E-paper panel power, boost and connector | [07-epaper.md](07-epaper.md) |
| 8 | Board, layout and fabrication | [08-board-and-fab.md](08-board-and-fab.md) |
| 9 | Bring-up and test | [09-bringup.md](09-bringup.md) |
| 10 | Headlights (RGB LEDs) and buttons | [10-headlights-buttons.md](10-headlights-buttons.md) |

Related: [schematic](schematic.pdf), [assembly drawing](assy.pdf), [top copper](top_copper.png), [bottom copper](bottom_copper.png), [silkscreen](top_silk.png), and the board [README](../README.md).

## Conventions

- **Source of truth:** `design.py` holds every part, pin, net and position. The schematic, the board and the tables in these docs are generated from it. After editing `design.py` or `lcsc.py`, run `python3 gen_docs.py` to refresh the tables.
- **Positions** are in mm from the board edges, in the enclosure frame:
  - **X** is measured from the board's front edge (the end toward the bus's front bumper, where the test points are).
  - **Z** is measured from the board's bottom edge (toward the wheels).
  - **rot** is the footprint rotation in the enclosure frame.
- **Net names** are the names printed on the schematic and used in the board file, shown like `VSYS`.
- **JLC column:** B = Basic part (no setup fee), E = Extended part (about $3 feeder fee per line).

## Block diagram

```mermaid
flowchart LR
  USB["USB-C on the face<br/>(hand-wired)"] -->|VBUS, D+/D-| J["J1 header / J2 JST"]
  J --> ESD["D1 USBLC6<br/>ESD"]
  ESD -->|VBUS| CHG["U1 BQ25180<br/>charger + power path"]
  ESD -->|D+/D-| MCU["U5 ESP32-C6-MINI-1"]
  BAT["LiPo on J3"] --- PROT["U4 DW01A + Q1 8205A<br/>protection"]
  PROT -->|VBAT| CHG
  PROT -->|VBAT| GAUGE["U3 MAX17048<br/>fuel gauge"]
  CHG -->|VSYS| BUCK["U2 TPS62840<br/>3.3 V buck"]
  BUCK -->|3V3| MCU
  BUCK -->|3V3_SENS| SENS["U6 LIS2DW12<br/>U7 TMP1075"]
  BUCK -->|3V3| LSW["U8 TPS22917<br/>panel load switch"]
  LSW -->|3V3_EPD| EPD["J5 panel FPC<br/>+ boost Q2/L2"]
  MCU -->|SPI| EPD
  MCU <-->|I2C| CHG
  MCU <-->|I2C| GAUGE
  MCU <-->|I2C| SENS
  MCU -->|LED_R/G/B| HL["J6: two RGB headlights<br/>(hand-wired)"]
  BTN["Rear button on J7<br/>+ SW2"] -->|TS/MR| CHG
  CHG -->|CHG_INT| MCU
```

## Power tree

```mermaid
flowchart TD
  VBUS["VBUS 5 V"] --> U1["U1 BQ25180"]
  CELL["Cell + (BAT_P)"] -->|JP1 I_BAT| VBAT["VBAT"]
  VBAT <--> U1
  U1 --> VSYS["VSYS: 4.5 V on USB, about VBAT on battery"]
  VSYS --> U2["U2 TPS62840"]
  U2 --> V33["3V3 (inner plane In2)"]
  V33 -->|JP2 I_MCU| V33M["3V3_MCU: ESP32"]
  V33 -->|JP3 I_SENS| V33S["3V3_SENS: accelerometer, temp sensor"]
  V33 -->|U8, EPD_PWR_EN| V33E["3V3_EPD: panel and boost"]
  V33 --> PU["I2C and interrupt pull-ups"]
```

The three 0 Ω jumpers (JP1 to JP3, 0805) let you lift one end and put an ammeter across the pads to measure battery, MCU or sensor current.

## Shared buses

**I2C** (`I2C_SDA` on IO6, `I2C_SCL` on IO7, 4.7 kΩ pull-ups R8 and R9 to `3V3`):

<!-- gen:i2c -->
| Device | Ref | Address (7-bit) | Supply |
|---|---|---|---|
| BQ25180 | U1 | 0x6A | runs from `VBUS` or `VBAT` |
| MAX17048 | U3 | 0x36 | `VBAT` |
| LIS2DW12 | U6 | 0x19 | `3V3_SENS` |
| TMP1075 | U7 | 0x48 | `3V3_SENS` |
<!-- /gen -->

**ESP32-C6 pin map:**

<!-- gen:gpio -->
| ESP32-C6 pin | Module pad | Net |
|---|---|---|
| 3V3 | 3 | `3V3_MCU` |
| IO2 | 5 | `SENS_ALERT` |
| IO3 | 6 | `EPD_PWR_EN` |
| EN | 8 | `ESP_EN` |
| IO4 | 9 | `BTN2` |
| IO5 | 10 | `LED_B` |
| IO0 | 12 | `ACC_INT1` |
| IO1 | 13 | `CHG_INT` |
| IO6 | 15 | `I2C_SDA` |
| IO7 | 16 | `I2C_SCL` |
| IO12/D- | 17 | `USB_DN` |
| IO13/D+ | 18 | `USB_DP` |
| IO14 | 19 | `LED_R` |
| IO15 | 20 | `LED_G` |
| IO8 | 22 | `ESP_IO8` |
| IO9 | 23 | `BTN_BOOT` |
| IO18 | 24 | `EPD_MOSI` |
| IO19 | 25 | `EPD_SCK` |
| IO20 | 26 | `EPD_CS` |
| IO21 | 27 | `EPD_DC` |
| IO22 | 28 | `EPD_RST` |
| IO23 | 29 | `EPD_BUSY` |
| RXD0 | 30 | `UART_RX` |
| TXD0 | 31 | `UART_TX` |
<!-- /gen -->

**Shared interrupt:** `SENS_ALERT` (IO2) is open-drain, wired-OR between the MAX17048 `~ALRT` and the TMP1075 `ALERT`, with R10 10 kΩ to `3V3`. Read both devices to find the source.

## Sleep current budget (estimate)

| Part | Sleep state | Typical |
|---|---|---|
| ESP32-C6 | deep sleep, RTC timer | about 7 µA |
| TPS62840 | power-save, light load | about 0.06 µA quiescent plus conversion losses |
| BQ25180 | battery only | a few µA |
| DW01A | normal | about 3 µA |
| MAX17048 | hibernate | about 3 µA (about 23 µA if left active) |
| LIS2DW12 | low-power mode | about 1 µA |
| TMP1075 | shutdown or one-shot | under 1 µA (a few µA if converting continuously) |
| TPS22917 + panel | off | under 1 µA |
| **Total** | | **about 15 to 20 µA** |

Measure it at JP1 (see [09-bringup.md](09-bringup.md)). Wake-ups for Wi-Fi and panel refreshes will dominate the real battery life.

## Open items for rev A

- **USB-C breakout on the face:** must have 5.1 kΩ pull-downs on CC1 and CC2, or USB-C to USB-C chargers won't supply 5 V. See [01-usb-input.md](01-usb-input.md).
- **Panel power-on surge:** the load switch's slow-start pin is open. See [07-epaper.md](07-epaper.md).
- **L2 saturation current** (370 mA) against the panel boost's unknown peak. See [07-epaper.md](07-epaper.md).
- **Shell holes:** two 3 mm holes in the headlights and one for the rear button beside the USB-C. BOOT (SW1) stays inside, for recovery only.
