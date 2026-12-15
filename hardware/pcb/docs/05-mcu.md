# 5. MCU (ESP32-C6-MINI-1-N4)

## What it does

U5 runs everything: Wi-Fi to fetch Muni arrivals, SPI to the panel, I2C to the charger, gauge and sensors, and deep sleep between updates. The module includes the ESP32-C6, 4 MB of flash, a 40 MHz crystal and a PCB antenna.

## Parts

<!-- gen:parts MCU -->
| Ref | Value | Footprint | MPN | LCSC | JLC | Position X, Z, rot |
|---|---|---|---|---|---|---|
| U5 | ESP32-C6-MINI-1-N4 | `ESP32-C6-MINI-1` | ESP32-C6-MINI-1-N4 | C5736265 | E | 89.3, 6.8, 90° |
| C8 | 10u 6V3 | `C_0603_1608Metric` | CL10A106KP8NNNC | C19702 | B | 78.5, 12.0, 90° |
| C9 | 100n | `C_0402_1005Metric` | CL05B104KO5NNNC | C1525 | B | 78.5, 9.0, 90° |
| R5 | 10k | `R_0402_1005Metric` | 0402WGF1002TCE | C25744 | B | 76.5, 16.0, 0° |
| C10 | 1u | `C_0402_1005Metric` | CL05A105KA5NQNC | C52923 | B | 76.5, 14.0, 0° |
| R6 | 10k | `R_0402_1005Metric` | 0402WGF1002TCE | C25744 | B | 73.5, 14.0, 0° |
| R7 | 10k | `R_0402_1005Metric` | 0402WGF1002TCE | C25744 | B | 73.5, 12.0, 0° |
| SW1 | BOOT | `SW_Push_1P1T_XKB_TS-1187A` | TS-1187A-B-A-B | C318884 | B | 22.5, 28.5, 0° |
| JP2 | 0R (I_MCU) | `R_0805_2012Metric` | 0805W8F0000T5E | C17477 | B | 79.0, 17.5, 90° |
| R8 | 4k7 | `R_0402_1005Metric` | 0402WGF4701TCE | C25900 | B | 49.0, 27.0, 90° |
| R9 | 4k7 | `R_0402_1005Metric` | 0402WGF4701TCE | C25900 | B | 50.5, 27.0, 90° |
| R10 | 10k | `R_0402_1005Metric` | 0402WGF1002TCE | C25744 | B | 52.0, 27.0, 90° |
<!-- /gen -->

## Pin map

<!-- gen:pins MCU -->
**U5 ESP32-C6-MINI-1-N4**

| Pad | Pin | Net |
|---|---|---|
| 1 | GND | `GND` |
| 2 | GND | `GND` |
| 3 | 3V3 | `3V3_MCU` |
| 4 | NC | not connected |
| 5 | IO2 | `SENS_ALERT` |
| 6 | IO3 | `EPD_PWR_EN` |
| 7 | NC | not connected |
| 8 | EN | `ESP_EN` |
| 9 | IO4 | `BTN2` |
| 10 | IO5 | `LED_B` |
| 11 | GND | `GND` |
| 12 | IO0 | `ACC_INT1` |
| 13 | IO1 | `CHG_INT` |
| 14 | GND | `GND` |
| 15 | IO6 | `I2C_SDA` |
| 16 | IO7 | `I2C_SCL` |
| 17 | IO12/D- | `USB_DN` |
| 18 | IO13/D+ | `USB_DP` |
| 19 | IO14 | `LED_R` |
| 20 | IO15 | `LED_G` |
| 21 | NC | not connected |
| 22 | IO8 | `ESP_IO8` |
| 23 | IO9 | `BTN_BOOT` |
| 24 | IO18 | `EPD_MOSI` |
| 25 | IO19 | `EPD_SCK` |
| 26 | IO20 | `EPD_CS` |
| 27 | IO21 | `EPD_DC` |
| 28 | IO22 | `EPD_RST` |
| 29 | IO23 | `EPD_BUSY` |
| 30 | RXD0 | `UART_RX` |
| 31 | TXD0 | `UART_TX` |
| 32 | NC | not connected |
| 33 | NC | not connected |
| 34 | NC | not connected |
| 35 | NC | not connected |
| 36 to 53 | GND (centre pads) | `GND` |
<!-- /gen -->

## Connections to other subsystems

<!-- gen:links MCU -->
| Net | Here | Also in | Test point |
|---|---|---|---|
| `3V3` | JP2.1, R8.2, R9.2, R10.2 | 3V3 buck, Charger, E-paper, Headlights and buttons, Sensors | TP4 |
| `ACC_INT1` | U5.12 | Sensors |  |
| `BTN2` | U5.9 | Headlights and buttons |  |
| `CHG_INT` | U5.13 | Charger | TP15 |
| `EPD_BUSY` | U5.29 | E-paper | TP16 |
| `EPD_CS` | U5.26 | E-paper |  |
| `EPD_DC` | U5.27 | E-paper |  |
| `EPD_MOSI` | U5.24 | E-paper |  |
| `EPD_PWR_EN` | U5.6 | E-paper |  |
| `EPD_RST` | U5.28 | E-paper |  |
| `EPD_SCK` | U5.25 | E-paper |  |
| `I2C_SCL` | U5.16, R9.1 | Battery, Charger, Sensors | TP14 |
| `I2C_SDA` | U5.15, R8.1 | Battery, Charger, Sensors | TP13 |
| `LED_B` | U5.10 | Headlights and buttons |  |
| `LED_G` | U5.20 | Headlights and buttons |  |
| `LED_R` | U5.19 | Headlights and buttons |  |
| `SENS_ALERT` | U5.5, R10.1 | Battery, Sensors |  |
| `USB_DN` | U5.17 | USB input | TP8 |
| `USB_DP` | U5.18 | USB input | TP7 |
<!-- /gen -->

## Design notes

- **Power:** `3V3_MCU` comes through JP2 (lift it to measure MCU current). C8 (10 µF) and C9 (100 nF) sit at the module's 3V3 pin.
- **Reset:** R5 (10 kΩ) and C10 (1 µF) on `EN` give Espressif's recommended power-on delay. TP11 (`ESP_EN`) is the reset: short it to GND briefly.
- **Boot strapping:**
  - IO8 is held high by R7. IO9 is held high by R6, and SW1 (BOOT) pulls it low.
  - Download mode = IO9 low and IO8 high at reset. Hold BOOT, then pulse `ESP_EN` (or power-cycle), then release BOOT.
  - With USB connected, `esptool` normally does this by itself, so BOOT is only for recovery.
- **Other strapping pins:** IO4 and IO5 (MTMS, MTDI) and IO15 (JTAG source select). IO5 and IO15 drive headlight LEDs, and IO4 goes to the spare button with a pull-up. All only pull toward 3V3, which matches their defaults.
- **Deep-sleep wake:**
  - On the C6, only the low-power GPIOs (IO0 to IO7) can wake the chip from deep sleep or hold a level in it.
  - The three interrupt lines are on IO0 (`ACC_INT1`), IO1 (`CHG_INT`) and IO2 (`SENS_ALERT`).
  - The panel enable is on IO3 (`EPD_PWR_EN`), so firmware can hold it low through sleep. R11 also holds it low.
- **Interfaces:** the panel SPI is on IO18 to IO23, I2C on IO6 and IO7 (any GPIO works on the C6), and USB on IO12 and IO13 (fixed). UART0 (TXD0, RXD0) goes to test points TP9 and TP10 for logs and recovery.
- **Headlights and spare button:** IO14 (`LED_R`), IO15 (`LED_G`) and IO5 (`LED_B`) sink the headlight LEDs. IO4 (`BTN2`) is the spare second button, a wake pin. See [10-headlights-buttons.md](10-headlights-buttons.md). No GPIOs are left free.
- **Antenna:**
  - The antenna end of the module sits on the board edge.
  - Espressif's footprint carries a keepout on all four copper layers under the antenna. No copper, vias or pours are there.
  - Keep screws, the battery and any metal out of that corner of the enclosure. The bus shell is plastic, which is fine.

## Firmware: pin map (moving over from the XIAO ESP32-C6)

| Function | GPIO |
|---|---|
| I2C SDA / SCL | 6 / 7 |
| Panel MOSI / SCK / CS / DC / RST / BUSY | 18 / 19 / 20 / 21 / 22 / 23 |
| Panel power enable (active high) | 3 |
| Accelerometer INT1 (wake) | 0 |
| Charger INT (wake, active-low pulses) | 1 |
| Gauge + temp ALERT (wake, active low) | 2 |
| BOOT button (active low) | 9 |
| UART0 TX / RX | 16 / 17 (TXD0 / RXD0) |

Wake configuration:

- **Same polarity on all three:** set the LIS2DW12 interrupt to active low (`CTRL3.H_LACTIVE` = 1) so all three wake lines are active low. The charger and alert lines already are.
- **Then:** `esp_sleep_enable_ext1_wakeup` with a mask of GPIO0 to GPIO2 and mode "any low", plus the RTC timer for scheduled refreshes.
- **Charger pulses are short:** the charger's interrupt is a 128 µs pulse. If wakes from it get missed, read the charger's flag register on every timer wake instead.
- **Before sleeping:** set IO3 low and hold it with `gpio_hold_en`.

## Bring-up and test

| Check | Where | Expected |
|---|---|---|
| MCU supply | JP2 output side | 3.3 V |
| Reset line | TP11 (`ESP_EN`) | about 3.3 V after a few ms |
| Boot log | TP9 (`UART_TX`) at 115200 baud, or USB serial | ROM boot messages |
| Flash | `esptool.py --chip esp32c6 flash_id` over USB | 4 MB flash detected |

## Risks and rev B ideas

- If Wi-Fi range is poor inside the bus, check what sits next to the antenna corner before suspecting the board.
- Rev B could swap one free GPIO for a battery-voltage ADC divider as a backup to the gauge. It isn't needed with the MAX17048.
