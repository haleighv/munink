# Flash map

How munink uses its 4 MB of flash (ESP32-C6-MINI-1-N4 on rev A, the same
size on the XIAO ESP32C6 prototype), what lives where, and the security
features that are planned but not turned on yet.

The table is in `firmware/xiao/partitions.csv`. **It can't change by OTA.**
A new layout means reflashing each unit over USB-C, so it's sized for
everything planned, including secure boot.

## Layout

| Offset | Size | Name | Type / subtype | Holds | Written by |
|---|---|---|---|---|---|
| 0x000000 | 64 KB | bootloader | | 2nd-stage bootloader (22 KB today) | `idf.py flash` |
| 0x010000 | 4 KB | partition table | | this layout | `idf.py flash` |
| 0x011000 | 24 KB | `nvs` | data / nvs | settings and slow-changing state | the app |
| 0x017000 | 8 KB | `otadata` | data / ota | which app slot boots, rollback state | bootloader, app |
| 0x019000 | 12 KB | `fctry` | data / nvs, read-only | per-unit factory data | `scripts/provision.sh` only |
| 0x01C000 | 16 KB | (free) | | slack | |
| 0x020000 | 1.75 MB | `ota_0` | app / ota_0 | firmware slot A | `idf.py flash`, OTA |
| 0x1E0000 | 1.75 MB | `ota_1` | app / ota_1 | firmware slot B | OTA |
| 0x3A0000 | 128 KB | `coredump` | data / coredump | last crash | panic handler |
| 0x3C0000 | 256 KB | `log` | data / 0x40 | flash log ring (planned) | the app |

Why these numbers:

- **Table at 0x10000, not the default 0x8000.** Secure boot and flash
  encryption make the bootloader bigger. With the table at 0x10000 the
  bootloader has 64 KB and can grow without moving anything.
- **App slots 1.75 MB.** The app is 1.27 MB today (28% free). The build
  warns at 90% (`scripts/build_xiao.sh`) and fails if it doesn't fit.
- **`fctry` separate from `nvs`.** `app_main.c` erases `nvs` if it can't
  init it. Keeping factory data in its own read-only partition means a
  corrupt settings store can never take the API key or passwords with it.
- **No factory app.** Recovery is the ROM bootloader over USB, which
  nothing can overwrite.
- **`coredump` 128 KB.** About 9 app tasks plus the Wi-Fi and network
  tasks. An overflow loses the whole dump, so it's sized with headroom.

## Settings (`nvs`, read/write)

Today everything is in one namespace, `munink` (`lib/config.c`):
`wifi_ssid`, `wifi_pass`, `api_key`, `stop_code`, `serial`.

Planned namespaces as the firmware grows:

| Namespace | Keys |
|---|---|
| `munink` | Wi-Fi, stop code, API key override, serial (today's keys) |
| `sys` | schema version, device mode (diag/user), battery mode intent (ship/normal), fault counters by type, last reset reason |
| `app` | display mode (shake / scheduled / plugged in), route filter |

Rules:

- **Write rarely.** NVS is for settings and slow counters. Anything that
  changes every wake (wake count, last fetch, the last frame) lives in
  RTC memory instead, which saves power and flash wear.
- **Wi-Fi credentials are ours.** The driver's own NVS storage is off
  (`CONFIG_ESP_WIFI_NVS_ENABLED=n`, and `WIFI_STORAGE_RAM`), so the
  password exists once, and a factory reset (`config clear all`) really
  removes it.
- **Factory reset erases `nvs` only.** `fctry` survives it.

## Factory data (`fctry`, read-only)

Written once per unit over USB by `scripts/provision.sh`. The partition is
flagged `readonly`, so the app can't change it, even by a bug.

| Key | Holds | Used by |
|---|---|---|
| `board` | `proto` or `revA` | boot check against `CONFIG_MUNINK_BOARD`, `sys info` |
| `api_key` | this unit's 511.org token | default API key (see below) |
| `setup_pw` | password for the setup access point | planned: WPA2 on the setup AP |
| `cli_pw` | password for `unlock` | CLI diagnostics |

- **API key.** The factory key is the default, held in RAM only. A key
  saved from the setup page or `config set api_key` wins; clearing that
  falls back to the factory key on the next boot.
- **Firmware version isn't stored.** It's in each app image's descriptor
  (`esp_app_get_description()`, from `git describe`), so it can't go stale.
- **The serial number isn't either.** `settings.c` makes it from the MAC
  (`MUN-XXXXXX`).
- **No private keys, ever.** Signing keys stay on the build machine. A
  unit only ever holds public keys, and those are built into the bootloader
  and app, not stored here.

### Provisioning a unit

```
cd firmware
./scripts/provision.sh revA --api-key <511 token> [--port /dev/cu.usbmodem...]
```

- Generates a setup password and an unlock password if you don't pass them.
- Writes the image with `parttool.py write_partition`.
- Appends a row to `firmware/factory/units.csv` (gitignored): date, MAC,
  board and the secrets. That's the list for rotating or revoking a key.
- `--dry-run` builds the image and prints it with secrets hidden.

### Board ID

Each firmware build is for one board (`CONFIG_MUNINK_BOARD` in
menuconfig: `proto` today, `revA` once its board port exists). At boot the
firmware compares that to the unit's `board` key and logs an error on a
mismatch; `sys info` shows both. No hardware change is needed, so this
works on the prototype and on rev A as built. Planned: OTA refuses an
image built for a different board.

## OTA

- Two slots. A new image is written to the slot that isn't running, then
  boots in **pending verify**.
- The first good fetch (Wi-Fi, TLS, the 511 API and the parser all
  working) confirms it (`task_transit.c`). If it crashes or resets first,
  the bootloader rolls back to the old slot
  (`CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE`).
- `sys info` shows the running slot and its state.
- Still to build: the download itself (`esp_https_ota`), where updates come
  from, and signature checks (see the security plan).

## Core dump

- On a panic or watchdog, the panic handler writes an ELF core dump to
  `coredump`: registers, every task's stack, backtraces. Then it reboots.
- `flash coredump` on the CLI prints the crashed task and PC.
  `flash coredump erase` clears it.
- `scripts/coredump.sh [port] [elf]` reads and decodes the full dump on
  the host. Decoding needs the exact ELF of the firmware that crashed:
  `scripts/build_xiao.sh` keeps one per version in `firmware/elf/`
  (gitignored).
- Planned: count each crash in `sys` and enter a safe mode (no Wi-Fi, an
  error screen) after 3 in a row without a good fetch, so a crash loop
  can't drain the battery.

## Flash log (planned)

- Log lines go to a ~4 KB ring in RTC memory (through ESP-IDF's
  `esp_log_set_vprintf` hook), which survives deep sleep and a panic reset.
- The RAM ring is written to `log` when it fills, before deep sleep if
  anything was WARN or worse, and on the boot after a crash.
- Format: a ring of 4 KB sectors. Each record has a sequence number, boot
  count, timestamp, level, length and CRC. The oldest sector is erased
  when the ring wraps. A torn write (brownout, pulled battery) fails its
  CRC and is skipped.
- Wear: 64 sectors at a few KB a day is nothing.
- LP memory on the C6 is about 16 KB and the last frame already uses
  4.7 KB, so the RAM ring stays small.

## Security plan

Planned, **not turned on**. The layout already makes room for all of it.
Each step below burns eFuses, so it can't be undone on that unit: try each
one on a spare unit first.

| Feature | What it protects | Config | Irreversible part |
|---|---|---|---|
| Signed app images | Only firmware you signed can be installed by OTA | `CONFIG_SECURE_SIGNED_APPS_NO_SECURE_BOOT` (or secure boot) | none on its own |
| Secure boot v2 | Only signed bootloader and apps run at all | `CONFIG_SECURE_BOOT` | key digest burned in eFuse |
| Flash encryption (release mode) | Firmware, settings and factory data can't be read off the chip | `CONFIG_SECURE_FLASH_ENC_ENABLED` | encryption key and mode eFuses |
| NVS encryption | Wi-Fi password and API keys encrypted at rest | `CONFIG_NVS_ENCRYPTION`, HMAC key in eFuse (no extra partition) | HMAC key eFuse |
| Secure download mode / JTAG off | No reading flash over USB, no debugger | eFuses `ENABLE_SECURITY_DOWNLOAD`, `DIS_USB_JTAG` | eFuses |
| Release builds | CLI starts at the user level, no dev level | `CONFIG_MUNINK_RELEASE` | none |

Order when the time comes:

1. Signed app images and the OTA download.
2. Release builds for gift units.
3. Secure boot and flash encryption together, on a spare unit first.
4. NVS encryption and the download-mode and JTAG eFuses last, since after
   them a unit can only be fixed by OTA.

## CLI levels

The console runs at one level at a time (`lib/cli.h`). Rows above the
current level act as unknown commands, so a locked unit doesn't reveal
them.

| Level | Who | Gets |
|---|---|---|
| user | a locked unit (release builds, or once secure boot is on) | `sys info`, `bus`, `wifi`, `config` (show only), `setup`, `shutdown`, `unlock` |
| diag | after `unlock <cli_pw>` | logs, core dump, partitions, factory data (secrets as set/not set), sensors, display tests, `config set` |
| dev | dev builds | everything |

`lock` drops back to user. Dev builds start at dev, and a bare `unlock`
returns there.

## Moving a unit to this layout

The old layout (single 1.5 MB app at 0x10000, `nvs` at 0x9000) is
incompatible. Once per unit, from `firmware/`:

1. `rm xiao/sdkconfig` so the new `sdkconfig.defaults` apply.
2. `./scripts/flash.sh --erase`. This wipes settings: put `STOP_CODE` (and
   Wi-Fi, API key) in `secrets.h` first, or the unit boots into setup mode.
3. Quit the monitor (`Ctrl+]`), then
   `./scripts/provision.sh proto --api-key <token>` (or `revA`).
4. Reset in the monitor and check: the boot log says
   `fctry: board proto, api key set`, and `sys info`, `flash part` and
   `flash fctry` look right.

Notes from moving the prototype (2026-12-28):

- The USB console drops and reconnects on every reset, so the monitor
  misses the first boot lines. `sys info` shows the same facts.
- esptool prints the C6's 8-byte 802.15.4 address as `MAC:`. The Wi-Fi MAC
  is `BASE MAC:`, which is what `provision.sh` records.
