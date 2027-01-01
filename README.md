# munink

See when the next bus is coming!

E-ink display for Muni arrival times, in a 3D-printed bus, on a Seeed XIAO ESP32C6. Shake it to turn it on: it shows the splash for 1.5 s, then fetches arrivals from 511.org and updates them every minute. Shake it again to turn it off.

Working prototype. See [docs/ROADMAP.md](docs/ROADMAP.md) for what's next, and [docs/SETUP.md](docs/SETUP.md) for first-time Wi-Fi setup.

## Hardware

| Part | Notes |
| --- | --- |
| Seeed XIAO ESP32C6 | ESP32-C6 rev v0.2, 4 MB flash, USB-C is USB-Serial/JTAG |
| Good Display GDEY029T94 | 2.9" e-paper, 296x128, SSD1680, partial refresh ~0.3 s |
| Good Display DESPI-C02 | 24-pin FPC adapter with the panel's boost circuit |
| SparkFun ADXL362 breakout (SEN-11446) | Wake-on-motion accelerometer, ~270 nA |
| 3.7 V LiPo, 600 mAh (603040) | 6 x 30 x 40 mm. Use a protected cell: the XIAO charges at 100 mA but has no over-discharge cutoff |
| USB-C panel breakout | In the rear bumper, for charging only (V to 5V, G to GND). The XIAO's own USB-C is for flashing |
| 20 x 55 mm protoboard | XIAO and accelerometer socketed, plus the resistors below |
| Printed enclosure | `hardware/cad/`, see its README |

### Wiring

| XIAO | Goes to |
| --- | --- |
| D8 (GPIO 19) | SPI SCK: DESPI SCK, ADXL362 SCLK |
| D10 (GPIO 18) | SPI MOSI: DESPI SDI, ADXL362 MOSI |
| D9 (GPIO 20) | SPI MISO: ADXL362 only |
| D3 (GPIO 21) | DESPI CS |
| D4 (GPIO 22) | DESPI D/C |
| D6 (GPIO 16) | DESPI RES |
| D7 (GPIO 17) | DESPI BUSY |
| D5 (GPIO 23) | ADXL362 CS, with a 10k pull-up to 3V3 |
| D0 (GPIO 0) | ADXL362 INT1 (deep sleep wake) |
| D1 (GPIO 1) | Battery sense: BAT+ to 1M to D1 to 1M to GND, 0.1 uF D1 to GND |
| 3V3 / GND | DESPI, ADXL362 |
| 5V | USB-C breakout V |
| BAT+ / BAT- pads | LiPo, through a JST-PH pigtail |

`board.h` is the pin map in code. D2 is the only free pin.

### XIAO pins worth knowing

| GPIO | Use |
| --- | --- |
| 3 | RF switch power, active low. Must be low for good Wi-Fi |
| 14 | Antenna select: low = onboard ceramic, high = U.FL |
| 15 | User LED |
| 9 | BOOT button. Hold while plugging in USB to force download mode |

ESP-IDF doesn't know about the RF switch; `task_wifi.c` sets it up.

## Layout

```
docs/                   roadmap, setup guide, flash map, worklog
hardware/cad/           enclosure (CadQuery source, STEP files, renders)
firmware/
├── CMakeLists.txt      host build: lib/ + unit tests
├── lib/                portable code (no ESP-IDF, no RTOS)
│   ├── hal/            interfaces: spi, gpio, time, accel
│   └── drivers/        adxl362, ssd1680: talk only through hal/
├── port/esp32/         ESP-IDF implementations of the hal interfaces
├── tests/              host unit tests (Unity), fake parts behind hal/
├── scripts/            build, flash, monitor, test, provision, coredump, addr2line
├── factory/            per-unit secrets and settings backups (gitignored)
├── elf/                one ELF per build, for decoding crashes (gitignored)
├── crash/              core dumps pulled from units (gitignored)
└── xiao/               ESP-IDF project for the board
    ├── partitions.csv  flash map (docs/FLASH.md)
    └── main/           board.c (device instances), tasks, CLI, app_main

Drivers follow one pattern: the caller owns the instance, `x_init(dev,
bus...)` binds it (no globals), calls return 0 or a negative errno, and a
driver that implements a generic interface (`hal_accel_s`) embeds it as
its first member. `board.c` is the only file that knows which chip is on
which pins.
```

## Setup

ESP-IDF v6.1.1, installed with EIM:

```
brew tap espressif/eim
brew install eim
eim install
```

Secrets live in `firmware/xiao/main/secrets.h` (not checked in):

```
cp firmware/xiao/main/secrets.h.example firmware/xiao/main/secrets.h
```

Fill in Wi-Fi credentials, a 511 token (free, from https://511.org/open-data)
and your stop code (`STOP_CODE`). After `flash.sh --erase` they refill the
settings, so a dev unit skips the setup page.

Each unit also gets factory data once (board ID, API key, passwords):

```
cd firmware
./scripts/provision.sh proto --api-key "$(grep TRANSIT_API_KEY xiao/main/secrets.h | cut -d'"' -f2)"
```

Close the serial monitor first; it holds the USB port.

## Build and flash

```
firmware/scripts/build_xiao.sh      # build
firmware/scripts/flash.sh [port]    # build, flash, monitor
firmware/scripts/monitor.sh [port]  # monitor only
firmware/scripts/test.sh            # host unit tests
```

The scripts activate ESP-IDF if `idf.py` isn't on PATH. Set `IDF_ACTIVATE` if the EIM activation script isn't in `~/.espressif/tools/`.

In VS Code: Cmd+Shift+B builds, and "Tasks: Run Task" has flash, monitor, and host tests.

Monitor: `Ctrl+]` quits, `Ctrl+T Ctrl+R` resets the board.

## CLI

Type `?` in the monitor for the list, `? <cmd>` for one command or group.
Commands are grouped by module (`sys`, `flash`), and each has a level:
release units start at **user**, `unlock <password>` opens **diag**, and
dev builds run at **dev** (everything). Details: [docs/FLASH.md](docs/FLASH.md#cli-levels).

| Command | Level | Does |
| --- | --- | --- |
| `bus [fetch]` | user | last arrivals, or fetch new ones |
| `wifi` | user | link state, IP, channel, RSSI |
| `config [set <key> <value> \| clear <key\|all>]` | user (set/clear: diag) | show or change settings |
| `setup` | user | restart into Wi-Fi setup mode |
| `shutdown` | user | "Off" screen, deep sleep until a hard shake |
| `system info` | user | firmware, board ID, serial, last reset reason, running slot, security state |
| `system version` / `system uptime` / `system reset` | user | version and build time, time since boot, software reset |
| `system tasks` / `system heap` | diag | task state and free stack, heap free now and lowest |
| `system log [level]` | diag | show or set the log level |
| `system crash <type>` | dev | crash on purpose to test core dumps (dev builds only) |
| `flash partitions` | diag | partition table |
| `flash coredump [erase]` | diag | last crash: reason, task, registers, stack addresses; or clear it |
| `flash factory` | diag | factory data, secrets as set/not set |
| `display <bus\|clear\|test\|splash>` | diag | redraw the e-paper |
| `accelerometer [id\|status\|stop\|selftest]` | diag | one x/y/z sample in mg, chip info, or self-test |
| `led <on\|off\|blink> [ms]` | diag | user LED mode |
| `sleep` | diag | deep sleep until a tap |
| `unlock <password>` / `lock` | user / diag | open diagnostics, or lock again |

## Flash, provisioning and crashes

Partition layout, factory data, OTA and the security plan:
[docs/FLASH.md](docs/FLASH.md).

- `scripts/provision.sh <proto|revA> --api-key <token>` writes a unit's
  factory data once over USB.
- `scripts/flash.sh --erase` wipes the chip. It backs up settings and
  factory data first and writes them back after.
- `scripts/unit_data.sh backup | show | restore` saves every setting and
  key of a unit to `firmware/factory/backups/` (gitignored), writes them
  back, copies settings to another unit, or sets one up from a settings
  file without the setup portal.
- `scripts/coredump.sh` pulls the last crash off a unit, saves it in
  `firmware/crash/` and decodes it (every task's backtrace). `show` and
  `gdb` reopen a saved one. See [docs/FLASH.md](docs/FLASH.md#core-dump).
- `scripts/addr2line.sh` turns pasted `flash coredump` output or any
  backtrace into function, file and line.

## 511 API notes

Real-time arrivals for one stop:

```
https://api.511.org/transit/StopMonitoring?api_key=KEY&agency=SF&stopCode=12345&format=json
```

- Stop 12345 is the 38 inbound (toward Salesforce Transit Center).
- Stop codes are per direction. They're on the sign at the stop and on sfmta.com.
- The response is gzip-compressed even when you don't ask for it. Use `curl --compressed`.
- Some developers report a UTF-8 BOM (`EF BB BF`) at the start of the JSON. Not seen on this stop so far, but skip it if present.
- Size for 3 arrivals: 666 bytes compressed, 2954 bytes uncompressed. About 1 KB per arrival.

Pull out just the arrivals:

```
curl -s --compressed "https://api.511.org/transit/StopMonitoring?api_key=KEY&agency=SF&stopCode=12345&format=json" \
  | jq '.ServiceDelivery.StopMonitoringDelivery.MonitoredStopVisit[].MonitoredVehicleJourney
        | {line: .LineRef, dest: .DestinationName, arrive: .MonitoredCall.ExpectedArrivalTime}'
```

Fields that matter:

| Field | Example |
| --- | --- |
| `MonitoredVehicleJourney.LineRef` | `"38"` |
| `MonitoredVehicleJourney.DestinationName` | `"Salesforce Transit Center"` |
| `MonitoredCall.ExpectedArrivalTime` | `"2026-12-01T00:03:12Z"` (UTC) |
| `ServiceDelivery.ResponseTimestamp` | server time; subtract from arrivals to skip SNTP |

### Gzip on the device

The ESP32-C6 ROM has miniz's inflate (`tinfl`), exposed by ESP-IDF as `#include "miniz.h"` in `esp_rom`. Gzip around the deflate data:

- 10-byte header `1f 8b 08 FLG ...`, then optional fields if FLG bits are set (FEXTRA, FNAME, FCOMMENT, FHCRC)
- raw deflate stream (call tinfl without `TINFL_FLAG_PARSE_ZLIB_HEADER`)
- 8-byte trailer: CRC32, then ISIZE (uncompressed length), both little-endian

ISIZE sizes the output buffer. `tinfl_decompress_mem_to_mem()` keeps an ~11 KB decompressor on the stack, so the calling task needs room for it.

## Power

- `sleep`: the ADXL362 watches for motion in its wake-up mode (~6 samples a second) and raises INT1 on a change over `POWER_WAKE_THRESH_MG` (150 mg). INT1 wakes the C6 through ext1. Waking is a reboot that goes straight to arrivals.
- `shutdown`: draws an "Off" screen, then the same sleep at `POWER_SHAKE_THRESH_MG` (800 mg), so only a deliberate shake turns it back on. That boot shows the splash, like a power-on.
- Shake to turn off: while it's on, the shake task (`task_shake.c`) reads the accelerometer at 100 Hz and runs `lib/shake.c`: 6 swings of more than 800 mg away from 1 g within 1.5 s count as a shake. Picking it up or setting it down doesn't. It then does the same as `shutdown`. It starts watching 3 s after boot, so the shake that turned it on doesn't turn it straight off.
- Both chip selects are held high through deep sleep so the floating SPI lines can't clock a write into either part.
- Expected sleep current is about 20 uA: XIAO ~15 uA, accelerometer under 1 uA, battery divider ~2 uA. Not measured yet.
- Wake time is mostly Wi-Fi connect and the TLS handshake. Decompressing and parsing 3 KB is around a millisecond.

## Status

- [x] Hello world, Wi-Fi station
- [x] Task layout, LED, Wi-Fi with reconnect, CLI
- [x] Fetch and parse arrivals (gzip, cJSON)
- [x] SSD1680 display driver, splash, arrivals screen
- [x] ADXL362 driver, tap-to-wake deep sleep
- [x] `shutdown` with shake to turn on
- [x] Enclosure, protoboard build
- [x] Flash map: OTA slots with rollback, read-only factory data, core dump
- [x] Board ID and per-unit provisioning
- [x] CLI tables with user / diag / dev levels
- [ ] Sleep current measurement
- [ ] Everything in [docs/ROADMAP.md](docs/ROADMAP.md)
