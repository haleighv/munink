# Rev A bring-up firmware

A standalone app for testing a new rev A board, before the product firmware
supports rev A. It's a plain command console on USB. `scripts/bringup.py`
drives it through the whole test in stages; you can also type the commands
yourself.

It uses the product's partition table and lands in `ota_0`, so settings
(`nvs`) and factory data (`factory`) are left alone. Flash the product
firmware over it when you're done.

## Run the staged test

From `firmware/`, in the ESP-IDF environment, with the monitor closed:

```
python scripts/bringup.py --cell-mah <your cell's mAh>
```

It flashes `prebuilt/` (or `build/` if you've built it), then walks through:

| Stage | Connect first | Tests |
|---|---|---|
| 0 Before power | nothing; bench supply for the rail checks | P1 to P5, U5 (you type meter readings, or skip) |
| 1 USB only | USB pigtail to J2 | U1 to U4, I1 to I4, C1, S1, S2, S4, S5, P7, E8, L5, L6, U7 |
| 2 Battery | test cell in J3 (polarity checked) | B1 to B3, B6, C3, C3i, C4, P8 (unplug USB: keeps running) |
| 3 Panel | power off, ribbon in, power on | E3, E4 (five patterns, you confirm each), E8 |
| 4 LED harness | power off, harness on J6, power on | L1, L2 (you confirm each color) |
| 5 Buttons | rear button on J7 if wired | C5 (informational), C6 (hardware off, optional) |
| 6 Sleep current | meter in the battery lead | Z1 (you type the uA reading), timer wake |

`--stages 3-6` picks up part way; `--no-flash` skips flashing. The report
goes to `firmware/factory/bringup/<mac>-<date>-<time>.txt` (gitignored).

## Commands (type them in any serial terminal)

`info`, `pins`, `scan`, `identity`, `i2c read|write|stress`, `charger
[watchdog off|current <mA>|on|off]`, `gauge [quickstart|alert <mV>|clear]`,
`temperature [alert|restore]`, `accelerometer [selftest]`, `panel power
on|off`, `panel test`, `panel fill white|black|checker|stripes|border`,
`led red|green|blue|white|off|cycle`, `edges [clear]`, `watch <gpio>
[seconds]`, `uart send|receive`, `sleep [seconds]`, `help`.

Panel commands need the battery in (above 3.3 V): turning the panel on
from USB alone browns out rev A. Add `force` to try anyway.

Every test prints a `RESULT <id> <PASS|FAIL|INFO> <details>` line; each
command ends with `@@END <ret>`.

## Build

```
cd firmware/bringup
idf.py set-target esp32c6
idf.py build
```

Copy `build/bootloader/bootloader.bin`, `build/partition_table/partition-table.bin`,
`build/ota_data_initial.bin` and `build/munink_bringup.bin` to `prebuilt/` to
update them.

## Known limits

- BQ25180 register bits other than the charge state, input good, charge
  current and watchdog are printed raw. Check them against the datasheet.
- Wake on tap, USB plug-in and the button (Z3 to Z6) need the product
  firmware; this app only tests the timer wake.
- The charger's interrupt may be masked by default, so C4 and C5 are
  informational rather than pass/fail.
