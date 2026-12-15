# 9. Bring-up and test

Work through these in order on the first board. Each step only powers what the previous step proved. Expected values and test point numbers come from the subsystem docs.

## 0. Before power

- [ ] Inspect under a loupe: U1 (BGA), U2, U3 and U6 seated. No bridges on J5 or U5.
- [ ] Check JLC's X-ray photos of U1 and U5, if they sent them.
- [ ] Resistance to GND (TP6): `VBUS` (TP1), `VSYS` (TP2), `VBAT` (TP3), `3V3` (TP4) all more than about 1 kΩ. No shorts.
- [ ] J3 polarity: pad 1 is +. Check your battery lead colours against the silk.

## 1. USB power, no battery

Use a USB source with a current meter, or a bench supply at 5 V with a 200 mA limit, on J1 or J2.

- [ ] TP1 `VBUS` about 5 V. Current under about 50 mA with the ESP32 unflashed.
- [ ] TP2 `VSYS` about 4.5 V (charger SYS regulation).
- [ ] TP4 `3V3` 3.27 to 3.33 V. If it's 3.2 V, check R4.
- [ ] TP5 `3V3_EPD` 0 V (panel switch off).
- [ ] TP11 `ESP_EN` high.

## 2. MCU

- [ ] Host sees the USB serial port. Run `esptool.py --chip esp32c6 flash_id`: 4 MB.
- [ ] Flash a test build that logs over USB and UART (TP9 at 115200 baud).
- [ ] If USB doesn't enumerate: swap D+ and D- at the face breakout, then try download mode (hold SW1 BOOT, short TP11 to GND, release).

## 3. I2C bus

- [ ] Scan: 0x19 (LIS2DW12), 0x36 (MAX17048), 0x48 (TMP1075), 0x6A (BQ25180).
- [ ] LIS2DW12 `WHO_AM_I` (0x0F) reads 0x44.
- [ ] TMP1075 reads a sensible temperature.
- [ ] BQ25180: disable the watchdog, read `STAT0`. It should report no battery or not charging.

## 4. Battery

- [ ] Unplug USB. Plug in the cell. TP17 `BAT_P` = TP3 `VBAT` = cell voltage. The board boots on battery.
- [ ] MAX17048 `VCELL` within about 20 mV of a meter on TP3.
- [ ] Plug USB back in. Set ICHG to 300 mA (code 57). The current into the cell rises (measure across JP1, or watch `VBAT` climb). `CHG_INT` pulses on TP15.
- [ ] Button (SW2, or the rear button on J7): hold about 10 s. The board turns off (TP2 about 0 V on battery). Press about 2 s: it comes back.
- [ ] Headlights and buttons: run the checks in [10-headlights-buttons.md](10-headlights-buttons.md).

## 5. Panel

- [ ] With the panel unplugged: drive IO3 high. TP5 rises to 3.3 V. Drive it low: back to 0 V within a few ms.
- [ ] Connect the panel ribbon (contacts toward the board, pin 1 at the low end, by the silk "1").
- [ ] Run a refresh. TP16 `EPD_BUSY` goes high during the refresh. On a scope, C20 (`VGH`) reaches about +20 V and C22 (`VGL`) about -20 V during the refresh.
- [ ] Watch `3V3` (TP4) on a scope at panel turn-on. If it dips below about 3.0 V, apply the fixes in [07-epaper.md](07-epaper.md).

## 6. Sleep current

- [ ] Flash firmware that configures every part for low power (charger watchdog off, gauge hibernate, LIS2DW12 low-power mode 1, TMP1075 shutdown, panel off with IO3 held low), then enters deep sleep.
- [ ] Unplug USB. Lift one end of JP1 and put a µA meter across its pads (a µCurrent or a meter on its µA range; mind the burden voltage).
- [ ] Expect about 15 to 20 µA. To find a hog, also measure JP2 (MCU only) and JP3 (sensors only).

## 7. Wake sources

- [ ] Tap or tilt the board: the ESP32 wakes on IO0 (`ACC_INT1`).
- [ ] Plug in USB: the ESP32 wakes on IO1 (`CHG_INT`), if charge-status interrupts are unmasked.
- [ ] Low-battery alert (set the MAX17048 `ATHD` high to test): the ESP32 wakes on IO2 (`SENS_ALERT`).

## Record

Note for each board: serial (from the 2D barcode if ordered), the `3V3` reading, sleep current, and any rework. Keep it next to these docs for rev B.
