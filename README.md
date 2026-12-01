# munink

See when the next bus is coming!

E-ink display for Muni arrival time using a Seeed XIAO ESP32C6. Flow: tap to wake, fetch arrivals from 511.org, update display, go back to sleep.

## Hardware

| Part | Notes |
| --- | --- |
| Seeed XIAO ESP32C6 | ESP32-C6 rev v0.2, 4 MB flash, USB-C is USB-Serial/JTAG |
| Good Display GDEY029T94 | 2.9" e-paper, 296x128, SSD1680, partial refresh ~0.3 s |
| Good Display DESPI-C02 | 24-pin FPC adapter with the panel's boost circuit |
| SparkFun ADXL362 breakout | Wake-on-motion accelerometer, ~270 nA |
| 3.7 V LiPo, ~1000 mAh | Protected cell; XIAO charges at 100 mA, no over-discharge cutoff |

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
firmware/
├── CMakeLists.txt      host build: lib/ + unit tests
├── lib/                portable code (no HAL, no RTOS)
├── tests/              host unit tests (Unity)
├── scripts/            build, flash, monitor, test
└── xiao/               ESP-IDF project for the board
    └── main/           tasks, CLI commands, app_main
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

Fill in Wi-Fi credentials and a 511 token (free, from https://511.org/open-data).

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

Type `?` in the monitor for the list.

| Command | Does |
| --- | --- |
| `version` | git version, IDF version, build time |
| `uptime` | time since boot |
| `tasks` | task state, priority, free stack |
| `heap` | free heap now and lowest ever |
| `led <on\|off\|blink> [ms]` | user LED mode |
| `wifi` | link state, IP, channel, RSSI |
| `log_level [level]` | show or set the log level |
| `reset` | software reset |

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

## Power plan

- Deep sleep on the XIAO is ~15 µA. A battery divider on the board would add ~10 µA, so gate it or use big resistors.
- Wake on tap (ADXL362 INT1 to an LP GPIO), connect Wi-Fi with a cached channel and BSSID, fetch, partial refresh, sleep.
- Wake time is mostly Wi-Fi connect and the TLS handshake. Decompressing and parsing 3 KB is around a millisecond.

## Status

- [x] Hello world, Wi-Fi station
- [x] Task layout, LED, Wi-Fi with reconnect, CLI
- [ ] Fetch and parse arrivals (gzip, cJSON)
- [ ] SSD1680 display driver
- [ ] ADXL362 tap-to-wake
- [ ] Deep sleep and power measurement
- [ ] Enclosure
