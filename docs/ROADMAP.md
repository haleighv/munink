# Roadmap

From working prototype to something good enough to give to friends.

The prototype works: tap to wake, live 511 arrivals, deep sleep, `shutdown`
with shake to turn back on, all in a printed bus on a XIAO ESP32C6 and a
protoboard.

## Phase 1: firmware on the current prototype

Ordered by what's needed before a unit leaves the house.

- [x] **Screen flashing.** Every screen change is now a partial refresh; the
      last frame survives deep sleep in RTC memory. Full refresh only on
      power-on, after a failed draw, on `clear`, and every 30 updates.
- [x] **Flash map.** Two 1.75 MB OTA slots with rollback, read-only factory
      data, core dump and log partitions, room for secure boot
      ([FLASH.md](FLASH.md)).
- [x] **Factory data and board ID.** `scripts/provision.sh` writes the
      board, API key and passwords once per unit; boot checks the board.
- [x] **CLI tables and levels.** Commands grouped by module, user / diag /
      dev levels, `unlock` with the factory password.
- [ ] **OTA updates.** The download (`esp_https_ota`), where updates come
      from, signed images, and refusing images for another board. Rollback
      and confirm-on-first-fetch are in.
- [ ] **Flash logging.** RTC ring plus the `log` partition, CLI to dump it.
      Core dumps are on (`flash coredump`, `scripts/coredump.sh`).
- [ ] **Crash counting and safe mode.** Fault counters in NVS; no Wi-Fi and
      an error screen after 3 crashes in a row.
- [ ] **Setup AP password.** WPA2 with the factory `setup_pw`, shown on the
      setup screen.
- [ ] **Release builds.** `CONFIG_MUNINK_RELEASE`, no `secrets.h`.
- [x] **Wi-Fi setup.** Access point on the device with a setup web page, so
      no phone app is needed. Credentials in NVS.
- [x] **Stop configuration.** Same setup page. Stop code in NVS.
- [ ] **Power flow.** Shake, show arrivals for N seconds, then sleep with the
      splash on the panel.
- [ ] **Arrival-scheduled mode.** Fetch, show clock times ("38: 8:14, 8:26")
      instead of minutes, then sleep until just before the next arrival and
      fetch again. Estimate: about 3 months per 1000 mAh at 10-minute
      headways, against about 9 days when refreshing every minute. Details:
      - Wake 1 to 2 min before the predicted arrival, and cap sleep at about
        10 min so a slipping bus gets rechecked.
      - Show "updated 8:09" so a stale time is obvious.
      - Set the clock from each fetch (HTTP `Date` header or SNTP); the sleep
        clock drifts, but every wake resyncs it.
      - Several routes or stops: wake at the earliest arrival.
      - No predictions (overnight, gaps): sleep until a fixed morning time.
      - Keep motion wake too (about 1 uA) for an on-demand fetch.
      - About 4 to 6 requests an hour, well under 511's 60 per hour.
      - Measure one wake cycle at JP1 on the new board to replace the
        0.1 mAh-per-update estimate.
- [ ] **Mode select.** Pick between shake-to-wake, arrival-scheduled and
      every-minute (plugged in), with the one user button (hold 2 to 3 s to
      cycle, shown on screen) or a setting on the setup page. No slide
      switch: IO4 and IO5 now go to the spare button and the headlights.
- [ ] **Battery reading and UI.** Read the D1 divider right after wake, before
      Wi-Fi starts. Battery level on screen, low-battery warning, and refuse to
      wake (sleep without the motion wake) below about 3.4 V.
- [ ] **Wi-Fi testing.** Connect-time and RSSI stats, retry and backoff policy,
      range checks around the house.

## Phase 2: custom PCB

- [ ] **ESP32-C6-MINI module** instead of the XIAO. Already FCC-certified.
- [ ] **USB-C with data** to the C6's native USB, so flashing and log dumps
      don't need the case opened.
- [ ] **Charger with a battery thermistor input** (for example TI BQ2518x),
      plus undervoltage cutoff from a protected cell or a protection IC.
- [ ] **Fuel gauge** (MAX17048) for a real battery percentage.
- [ ] **USB power detect on a wake-capable pin:** plug in to power on, and a
      charging indicator on screen.
- [x] **One user button,** on the rear wall beside the USB-C, wired to J7
      (SW2 on the board in parallel). It sits on the charger's TS/MR pin, so
      the charger times presses and raises `CHG_INT` (IO1, a wake pin):
      press to wake, hold 2 to 3 s for off or mode, hold 10 s for ship mode.
      J8 is a spare second button on IO4.
- [x] **RGB headlights:** two 3 mm common-anode RGB LEDs in the headlights,
      wired to J6, driven from IO14, IO15 and IO5 through R14 to R19.
- [ ] **Headlight and button firmware:** status colors (charging, Wi-Fi
      setup, fetching, errors, shutting down, low battery), charging color
      from the charger's status, and the press-length actions.
- [ ] **Cheaper I2C accelerometer.** ST LIS2DW12: built-in wake-up and tap
      detection at about 1 uA.
- [ ] **Low quiescent-current regulator.** The XIAO's regulator is a large
      part of today's ~15 uA sleep floor.

## Phase 3: mechanical, thermal, and test

- [ ] **Screen retention.** The panel pushes in when the front is pressed.
      Add a printed backer that presses it forward through thin foam.
- [x] **Enclosure for the custom PCB:** the Muni-style design in
      `hardware/cad/muni_style/` (standoffs, USB-C, 5 mm headlight holders,
      12 mm rear button), passing the QA in `hardware/cad/QA.md`. Not printed yet.
- [ ] **Thermal policy.** Charger thermistor plus the C6's internal sensor.
      No charging below 0 C or above 45 C; warn when it sits in hot sun.
      The panel is rated 0 to 50 C.
- [ ] **Testing:** sleep current, battery life, charge and thermal behavior,
      Wi-Fi range, drop.

## If the board is ever respun

- [ ] **J6 pin order.** Match the LED's legs: R A B G per LED (red by the
      flat), not A R G B, so each LED wires straight across. Then set
      `PIN_LED_G`/`PIN_LED_B` in `xiao/main/board.h` back to the board's net
      names, and give green 220R and blue 100R again.

- [ ] **Rear button on a GPIO.** J7 sits on the charger's TS/MR pin,
      which only reports hold times (no release), so the rear button
      moved to J8 (IO4). If the charger's button wake is still wanted,
      drive TS/MR from the same button through a small transistor.

## Open decisions

- What sleep shows: the splash, or the last arrivals with an "as of" time.
  Arrival-scheduled mode needs the second.
- Default mode for gifted units: shake-to-wake or arrival-scheduled.
- How many units. Under about 10, hand assembly with a module is fine.
- Shipping: LiPos have mailing restrictions; hand delivery is simpler.
