# Next board revision (rev B): changes to make

What to change on the next spin, and why, from rev A bring-up. Add to it
as things come up. Check items off when they're in the design, not when
they're built. ROADMAP.md tracks the firmware and product work.

## Before designing

- [ ] **Ask about every off-board part before designing around it** (USB
      panel plates, buttons, LEDs, holders, batteries, cables): get the
      exact part, its drawing, and what's on it. Rev A assumed the USB
      plate had CC pull-downs, and assumed the LED leg order. Both cost
      rework.

## USB

- [ ] **On-board USB-C receptacle.** Rev A brings USB in from a panel
      breakout through a cable to J2 (JST PH). That path flickers (power
      good drops out, input overvoltage flags every 30 s), and a crimp, a
      cable and a breakout are three more things to go wrong. On the board:
      5.1 kΩ from CC1 and CC2 to GND, ESD on VBUS, D+ and D-, VBUS straight
      to the charger.
      - The enclosure changes with it: the board's edge (X 122.6 now) has to
        reach the rear wall (X 140), or the port needs a short extension.
        Rerun the CAD QA (`hardware/cad/QA.md`) with the new board outline.
- [ ] **If a wall-mount (panel) USB-C connector is kept as an option:**
      make sure the 5.1 kΩ pull-downs are there. Either pick a plate that
      has them (check its schematic, not the listing), or bring CC1 and CC2
      to the board on the connector and fit the 5.1 kΩ on the main board.
      Without them a USB-C-to-C charger gives no 5 V, or pulses it.

## Headlights

- [ ] **J6 in the LED's leg order.** The Kingbright WP154A4SEJ3VBDZGW/CA
      runs R, A, B, G (red by the flat, anode longest). Rev A's J6 runs
      A R G B per LED, so each LED has red and anode crossed by hand, and
      firmware swaps the green and blue GPIOs. Next time: R A B G per LED
      (or per the LED actually chosen), silk each pin with its color.
      Then put `PIN_LED_G` / `PIN_LED_B` in `firmware/xiao/main/board.h`
      back to the net names, and the resistors back to green 220 Ω, blue
      100 Ω.

## Power and measurement

- [ ] **On-board battery switch.** A switch in series with the battery,
      so a unit can be turned fully off without unplugging the JST. Rated
      for the charge current (300 mA now, up to 1 A) and the load peaks.
- [ ] **Jumpers to break each rail for current measurement.** Links
      (2-pin 2.54 mm header with a shunt, or a solder jumper) in series
      with the battery, VSYS and 3V3, so a meter or PPK2 can go in line
      without cutting traces. Default closed.
- [ ] **Test point access.**
      - Every TP on the top side, labelled, with a GND pad next to it.
      - Big enough for a clip or a hook probe, not only a needle.
      - Reachable with the board in the open shell.
      - Add TPs for CC1/CC2, the button line, CHG_INT and the headlight
        lines.
      - Optional footprint for a shunt resistor in the battery line.

## Button

- [ ] **One rear button that drives both an interrupt GPIO and the
      charger's TS/MR.** The GPIO sees press and release at once, so
      gestures are instant (rev A moved the button to J8 on IO4 for this).
      TS/MR lets the button wake the unit from ship mode, and hard-reset it
      if the firmware hangs.
      - The two can't just be wired together. IO4's pull-up corrupts the
        thermistor reading on TS. TS is only biased for 4 ms of every
        200 ms on battery. The charger needs TS under 90 mV to count a
        press, too low to reach through a diode.
      - Needs a small circuit: for example, the button switches a logic-level
        MOSFET that pulls TS low, and the GPIO reads the button node.
      - It has to work in ship mode, when 3V3 is off.
      - Or use a two-pole button, one contact for each input.

## Also from rev A bring-up (suggested, to confirm)

- [ ] **Panel inrush on USB alone.** Switching the e-paper supply on with
      no battery browns out the board (the load switch's inrush is more
      than the charger's input can supply). Firmware works around it
      (`BOARD_EPD_MIN_BATT_MV`). Fix: a slower load switch turn-on, or more
      bulk capacitance on 3V3_EPD.
- [ ] **Battery reverse polarity.** One unit smoked from reverse polarity
      (many packs are wired the other way from Adafruit's). Add
      reverse-polarity protection on J3, or a keyed connector the wrong
      packs can't plug into.
- [ ] **Enclosure board outline.** Any change to the board edge, mounting
      holes, connector positions or tallest part updates
      `hardware/cad/components.py` first, then the CAD QA.
