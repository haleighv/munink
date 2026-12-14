# Roadmap

From working prototype to something good enough to give to friends.

The prototype works: tap to wake, live 511 arrivals, deep sleep, `shutdown`
with shake to turn back on, all in a printed bus on a XIAO ESP32C6 and a
protoboard.

## Phase 1: firmware on the current prototype

Ordered by what's needed before a unit leaves the house.

- [ ] **Screen flashing.** Updates look like a strobe. Check that partial
      refresh is really used between full refreshes, and do a full refresh
      only when changing screens or clearing ghosting (now every 10th update).
- [ ] **OTA updates.** The only way to fix a unit at a friend's house. Two
      app partitions with rollback; fits in the 4 MB flash.
- [ ] **Flash logging and core dumps.** Log ring buffer in flash, core dump
      partition, CLI commands to dump both, and host-side tools to decode them.
- [ ] **Wi-Fi setup.** Access point on the device with a setup web page, so
      no phone app is needed. Credentials in NVS.
- [ ] **Stop configuration.** Same setup page. Stop code (and agency) in NVS,
      replacing the compile-time `TRANSIT_STOP_CODE`.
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
- [ ] **Mode switch.** Pick between shake-to-wake, arrival-scheduled and
      every-minute (plugged in). Options:
      - Rev A, no new hardware: a setting on the setup page, a short press of
        SHIP (arrives as a `CHG_INT` pulse on IO1, which can wake the C6), or
        a double tap on the LIS2DW12.
      - Rev B: a slide switch on IO4 or IO5, which are free and can be read
        and wake the chip in deep sleep.
- [ ] **Battery reading and UI.** Read the D1 divider right after wake, before
      Wi-Fi starts. Battery level on screen, low-battery warning, and refuse to
      wake (sleep without the motion wake) below about 3.4 V.
- [ ] **CLI password.** `lock` / `unlock` with a password, locked by default
      on release builds.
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
- [ ] **Button on a wake-capable pin:** short press wakes, long press enters
      Wi-Fi setup, longer press factory resets.
- [ ] **Cheaper I2C accelerometer.** ST LIS2DW12: built-in wake-up and tap
      detection at about 1 uA.
- [ ] **Low quiescent-current regulator.** The XIAO's regulator is a large
      part of today's ~15 uA sleep floor.

## Phase 3: mechanical, thermal, and test

- [ ] **Screen retention.** The panel pushes in when the front is pressed.
      Add a printed backer that presses it forward through thin foam.
- [ ] **Enclosure for the custom PCB:** standoffs, button access, USB-C.
- [ ] **Thermal policy.** Charger thermistor plus the C6's internal sensor.
      No charging below 0 C or above 45 C; warn when it sits in hot sun.
      The panel is rated 0 to 50 C.
- [ ] **Testing:** sleep current, battery life, charge and thermal behavior,
      Wi-Fi range, drop.

## Open decisions

- What sleep shows: the splash, or the last arrivals with an "as of" time.
  Arrival-scheduled mode needs the second.
- Default mode for gifted units: shake-to-wake or arrival-scheduled.
- How many units. Under about 10, hand assembly with a module is fine.
- Shipping: LiPos have mailing restrictions; hand delivery is simpler.
