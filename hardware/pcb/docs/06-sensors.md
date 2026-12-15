# 6. Sensors (LIS2DW12 accelerometer, TMP1075 temperature)

## What they do

- **U6 LIS2DW12:** 3-axis accelerometer. It wakes the ESP32 on motion or tap (for example, picking the bus up refreshes the display), and it tells firmware which way the bus is sitting.
- **U7 TMP1075:** digital temperature sensor, ±1 °C class. It reads the temperature inside the enclosure, which firmware can show or use to skip refreshes when the panel is too cold (e-paper slows down near 0 °C).

Both share the I2C bus and the switched `3V3_SENS` rail.

## Parts

<!-- gen:parts Sensors -->
| Ref | Value | Footprint | MPN | LCSC | JLC | Position X, Z, rot |
|---|---|---|---|---|---|---|
| JP3 | 0R (I_SENS) | `R_0805_2012Metric` | 0805W8F0000T5E | C17477 | B | 56.0, 27.5, 90° |
| U6 | LIS2DW12 | `LGA-12_2x2mm_P0.5mm` | LIS2DW12TR | C189624 | E | 53.0, 34.0, 0° |
| C11 | 100n | `C_0402_1005Metric` | CL05B104KO5NNNC | C1525 | B | 56.0, 34.0, 90° |
| C12 | 100n | `C_0402_1005Metric` | CL05B104KO5NNNC | C1525 | B | 53.0, 37.0, 0° |
| U7 | TMP1075 | `VSSOP-8_3.0x3.0mm_P0.65mm` | TMP1075DGKR | C2864807 | E | 39.0, 35.0, 0° |
| C13 | 100n | `C_0402_1005Metric` | CL05B104KO5NNNC | C1525 | B | 39.0, 39.0, 0° |
<!-- /gen -->

## Pin map

<!-- gen:pins Sensors -->
**U6 LIS2DW12**

| Pad | Pin | Net |
|---|---|---|
| 1 | SCL | `I2C_SCL` |
| 2 | CS | `3V3_SENS` |
| 3 | SA0 | `3V3_SENS` |
| 4 | SDA | `I2C_SDA` |
| 5 | NC | `GND` |
| 6 | GND | `GND` |
| 7 | RES | `GND` |
| 8 | GND | `GND` |
| 9 | VDD | `3V3_SENS` |
| 10 | VDD_IO | `3V3_SENS` |
| 11 | INT2 | not connected |
| 12 | INT1 | `ACC_INT1` |

**U7 TMP1075**

| Pad | Pin | Net |
|---|---|---|
| 1 | SDA | `I2C_SDA` |
| 2 | SCL | `I2C_SCL` |
| 3 | ALERT | `SENS_ALERT` |
| 4 | GND | `GND` |
| 5 | A2 | `GND` |
| 6 | A1 | `GND` |
| 7 | A0 | `GND` |
| 8 | V+ | `3V3_SENS` |
<!-- /gen -->

## Connections to other subsystems

<!-- gen:links Sensors -->
| Net | Here | Also in | Test point |
|---|---|---|---|
| `3V3` | JP3.1 | 3V3 buck, Charger, E-paper, Headlights and buttons, MCU | TP4 |
| `ACC_INT1` | U6.12 | MCU |  |
| `I2C_SCL` | U6.1, U7.2 | Battery, Charger, MCU | TP14 |
| `I2C_SDA` | U6.4, U7.1 | Battery, Charger, MCU | TP13 |
| `SENS_ALERT` | U7.3 | Battery, MCU |  |
<!-- /gen -->

## Design notes

- **Supply:** `3V3_SENS` comes from `3V3` through JP3, so sensor current can be measured on its own. Each sensor has its own 100 nF cap (C11 and C12 on U6, C13 on U7).
- **LIS2DW12 address is 0x19:**
  - `CS` (pin 2) is tied to VDD, which selects I2C.
  - `SA0` (pin 3) is also tied to VDD. Both pins have internal pull-ups of about 20 kΩ at 3.3 V, and the one on SA0 can't be turned off. Tied to GND, SA0 would draw about 150 µA forever. Tied to VDD, neither pull-up draws anything.
  - `RES` (pin 7) goes to GND as the datasheet requires. Pin 5 is internally unconnected and also goes to GND.
- **Accelerometer interrupt:** `INT1` goes to IO0 (`ACC_INT1`), a deep-sleep wake pin. INT1 is push-pull and active high by default. Set `CTRL3.H_LACTIVE` = 1 for active low so it matches the other wake lines (see [05-mcu.md](05-mcu.md)). `INT2` is unconnected.
- **TMP1075 address is 0x48:** A0, A1 and A2 are all tied to GND. `ALERT` is open-drain on `SENS_ALERT`, shared with the MAX17048's `~ALRT` and pulled up by R10 (10 kΩ) on the MCU sheet.
- **Placement:** U7 sits well away from the buck (U2), the charger (U1) and the ESP32 (U5). In a closed enclosure it still reads a few degrees above room temperature while charging or during Wi-Fi bursts. Read it after the board has been asleep for a while.
- **I2C bus:** 4.7 kΩ pull-ups (R8, R9) to `3V3`. That is fine for 100 kHz and 400 kHz with this bus length.

<!-- gen:i2c -->
| Device | Ref | Address (7-bit) | Supply |
|---|---|---|---|
| BQ25180 | U1 | 0x6A | runs from `VBUS` or `VBAT` |
| MAX17048 | U3 | 0x36 | `VBAT` |
| LIS2DW12 | U6 | 0x19 | `3V3_SENS` |
| TMP1075 | U7 | 0x48 | `3V3_SENS` |
<!-- /gen -->

## Firmware

**LIS2DW12 (0x19)**
- **Mode:** low-power mode 1 at 12.5 Hz for motion wake, about 1 µA.
- **Wake-up interrupt:** `WAKE_UP_THS` and `WAKE_UP_DUR`, routed to INT1 through `CTRL4_INT1_PAD_CTRL`.
- **Latching:** set `CTRL3.LIR` = 1 so the line stays asserted until read. That way a short motion can't be missed while the ESP32 is waking.

**TMP1075 (0x48)**
- Use shutdown mode with one-shot conversions (`CFGR.SD` = 1, then set `OS` to trigger) between readings, instead of continuous conversion.

**Shared alert**
- On a `SENS_ALERT` wake, read the MAX17048 `STATUS` and the TMP1075 to find out which one asserted it.

## Bring-up and test

| Check | Where | Expected |
|---|---|---|
| Supply | JP3 output side | 3.3 V |
| I2C scan | firmware | 0x19 and 0x48 (plus 0x36 and 0x6A from the battery and charger) |
| Accelerometer | `WHO_AM_I` (0x0F) | 0x44 |
| Temperature | TMP1075 temperature register | room temperature plus a few °C |
| Sensor current | lift JP3, ammeter across it | about 1 to 3 µA once both are configured for low power |

## Risks and rev B ideas

- Removing JP3 while the I2C pull-ups stay powered feeds a little current into the unpowered sensors through their I/O pins. Only remove JP3 for measurements.
