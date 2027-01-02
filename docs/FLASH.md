# Flash map

How munink uses its 4 MB of flash (ESP32-C6-MINI-1-N4 on rev A, the same
size on the XIAO ESP32C6 prototype), what lives where, and the security
features that are planned but not turned on yet.

The table is in `firmware/xiao/partitions.csv`. **It can't change by OTA.**
A new layout means reflashing each unit over USB-C, so it's sized for
everything planned, including secure boot.

## Which build goes on which unit

`scripts/flash.sh` reads the unit's board ID (the `board` key in its factory
data) before it builds, and builds that board: `proto` or `revA`. It stops if
`--board` disagrees with the unit (`--force` overrides), and asks for
`--board` when the unit has no factory data yet (a blank or unprovisioned
chip). The two builds drive different pins. The prototype build holds GPIO23
high for its accelerometer, which on rev A is the panel's BUSY line.

- Build only: `scripts/build_xiao.sh [--board revA]` (prototype by default).
- Monitor: `scripts/monitor.sh --board revA` so backtraces decode against
  the rev A ELF.

## Layout

| Offset | Size | Name | Type / subtype | Holds | Written by |
|---|---|---|---|---|---|
| 0x000000 | 64 KB | bootloader | | 2nd-stage bootloader (22 KB today) | `idf.py flash` |
| 0x010000 | 4 KB | partition table | | this layout | `idf.py flash` |
| 0x011000 | 24 KB | `nvs` | data / nvs | settings and slow-changing state | the app |
| 0x017000 | 8 KB | `otadata` | data / ota | which app slot boots, rollback state | bootloader, app |
| 0x019000 | 12 KB | `factory` | data / nvs, read-only | per-unit factory data | `scripts/provision.sh` only |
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
- **`factory` separate from `nvs`.** `app_main.c` erases `nvs` if it can't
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
- **Factory reset erases `nvs` only.** `factory` survives it.

## Factory data (`factory`, read-only)

Written once per unit over USB by `scripts/provision.sh`. The partition is
flagged `readonly`, so the app can't change it, even by a bug.

Until 2026-12-31 the partition and its NVS namespace were called `fctry`.
The offset and size didn't change, so flashing new firmware (which writes
the new partition table) keeps the data, and the firmware still reads the
old namespace. Units don't need provisioning again.

| Key | Holds | Used by |
|---|---|---|
| `board` | `proto` or `revA` | boot check against `CONFIG_MUNINK_BOARD`, `system info` |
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
mismatch; `system info` shows both. No hardware change is needed, so this
works on the prototype and on rev A as built. Planned: OTA refuses an
image built for a different board.

## OTA

- Two slots. A new image is written to the slot that isn't running, then
  boots in **pending verify**.
- The first good fetch (Wi-Fi, TLS, the 511 API and the parser all
  working) confirms it (`task_transit.c`). If it crashes or resets first,
  the bootloader rolls back to the old slot
  (`CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE`).
- `system info` shows the running slot and its state.
- Still to build: the download itself (`esp_https_ota`), where updates come
  from, and signature checks (see the security plan).

## Backing up and restoring a unit

`scripts/unit_data.sh` copies a unit's settings and factory data to the
host and back, over USB. Close the monitor first.

| Command | Does |
|---|---|
| `unit_data.sh backup` | Reads `nvs` and `factory` into `firmware/factory/backups/<mac>/<date>-<time>/` and prints every key |
| `unit_data.sh show [mac]` | Prints the newest backup, or a unit's |
| `unit_data.sh restore` | Writes this unit's latest backup back: settings and factory data |
| `unit_data.sh restore --from <mac>` | Copies another unit's settings (Wi-Fi, stop, API key) to this one. Factory data stays, unless `--factory` |
| `unit_data.sh restore --settings <file>` | Writes a settings file you wrote by hand: sets up a unit without the setup portal |

A backup folder holds:

- `settings.csv`: every key in `nvs` (Wi-Fi SSID and password, API key,
  stop code, serial)
- `factory.csv`: board, factory API key, setup and unlock passwords
- `nvs.bin`, `factory.bin`: the raw partitions, as read
- `unit.txt`: MAC and date

Everything is plain text, secrets included. It lives under
`firmware/factory/` (gitignored) next to `units.csv`. Keep that folder off
anything shared or synced.

Restore builds fresh images from the CSVs rather than writing the raw
images back, so it works after a layout change and drops ESP-IDF's own
keys (RF calibration), which are rebuilt on the next boot.
`flash.sh --erase` runs backup before the erase and restore after.

A settings file is ESP-IDF's NVS CSV format (`esp_idf_nvs_partition_gen`).
Every value is a string; leave out keys you don't want set:

```
key,type,encoding,value
munink,namespace,,
wifi_ssid,data,string,My Network
wifi_pass,data,string,my wifi password
api_key,data,string,<511 token>
stop_code,data,string,12345
```

Once flash encryption is on (security plan), raw reads return ciphertext
and this tool stops working. Before then it needs a dev-level CLI export
over an unlocked console instead.

## Core dump

### What gets saved

- On a panic (bad pointer, illegal instruction, failed assert, `abort()`,
  stack overflow) or a watchdog, the panic handler writes an ELF core
  dump to `coredump`, then reboots. It holds every task's registers and
  stack, and the first 16 hex digits of the firmware ELF's SHA-256.
- Watchdogs: the interrupt watchdog (interrupts off for 300 ms) and the
  task watchdog (the idle task starved for 5 s, `CONFIG_ESP_TASK_WDT_PANIC`)
  both panic, so a hang leaves a dump instead of a frozen unit.
- One dump at a time. A new crash replaces the old one.
- Global variables aren't in the dump (`CONFIG_ESP_COREDUMP_CAPTURE_DRAM`
  is off: it wouldn't fit in 128 KB). Stack variables are.
- The boot after a crash logs `last reset: panic, core dump saved`.
  `system info` shows the last reset reason any time.

### On the unit

`flash coredump` (diag) prints what the chip can work out on its own:

```
reason   Load access fault
task     cli
pc       0x4201775a
ra       0x42017790
sp       0x4087e2a0
mcause   0x00000005 (load access fault)
mtval    0x00000000
app      6c2f2a2b1d3efdd4 (this build)
dump     0x3a0000, 9876 bytes
stack    0x42017790 0x4200d1c4 0x4200b0e2 ...
decode: scripts/coredump.sh, or scripts/addr2line.sh <addresses>
```

- `mtval` is the bad address for an access fault (0 above: a NULL
  pointer) or the bad instruction for an illegal instruction.
- `stack` lists words on the crashed task's stack that point into code.
  Most are return addresses, so it's a rough backtrace, but some are stale
  values. The decode on the host is exact.
- `flash coredump erase` clears it.

### On the host

Close the monitor first (it holds the port).

| Command | Does |
|---|---|
| `scripts/coredump.sh` | Reads `coredump` off the unit, saves `firmware/crash/<date>-<time>.bin` and a `.txt` report, prints the report: crashed task, registers, a backtrace of every task |
| `scripts/coredump.sh show <file.bin>` | Decodes a saved dump again |
| `scripts/coredump.sh gdb <file.bin>` | Opens a saved dump in gdb: `bt`, `info threads`, `thread N`, `frame N`, `info locals`, `p <var>` |
| `scripts/coredump.sh erase` | Clears the dump on the unit |
| `scripts/addr2line.sh` | Turns addresses into function, file and line. Paste the whole `flash coredump` output (`pbpaste \| scripts/addr2line.sh`), a backtrace from a log, or bare addresses |

- **The ELF must match** the firmware that crashed, or the decode is
  nonsense. `build_xiao.sh` and `flash.sh` copy every build's ELF to
  `firmware/elf/munink-<version>-<sha8>.elf` (gitignored). Both scripts
  hash the ELFs there and pick the one matching the dump (or the `app`
  line), and refuse to guess if none does. `-e <elf>` overrides.
- Units in the field run release builds, so keep `firmware/elf/` backed
  up. Without the ELF, a dump from that build can't be decoded.
- The monitor (`flash.sh`, `monitor.sh`) also decodes a panic backtrace
  live, if it's connected when the crash happens. `monitor.sh` needs
  `--board revA` on a rev A unit; `flash.sh` already uses the right build.

### Testing it

Dev builds have `system crash <type>`. The row isn't compiled into a release.

| Type | What happens | Expect (reason wording is ESP-IDF's) |
|---|---|---|
| `abort` | `abort()` | abort() was called |
| `assert` | a failed `assert()` | assert failed, with file and line |
| `load` | reads address 0 | load access fault: mcause 5, mtval 0 |
| `store` | writes address 0 | store access fault: mcause 7, mtval 0 |
| `illegal` | an illegal instruction | illegal instruction: mcause 2 |
| `stack` | endless recursion | stack protection fault |
| `hang` | a busy loop | task watchdog, after 5 s |
| `intwdt` | interrupts off, busy loop | interrupt watchdog, after 300 ms |

For each: run it, let the unit reboot, check the boot log line,
`flash coredump`, then `scripts/coredump.sh` and check the backtrace ends
in `crash_now` (`crash.c`) called from `cmd_crash` (`cli_cmds.c`).

### Planned

- Count crashes and enter a safe mode (no Wi-Fi, an error screen) after 3
  in a row without a good fetch, so a crash loop can't drain the battery.

## Flash log

Code: `firmware/lib/flashlog.c` (the format, host-tested),
`firmware/xiao/main/log_sink.c` (the hook, RAM ring and flusher).

- **Every log line** goes through ESP-IDF's `esp_log_set_vprintf` hook. It
  prints to the console with the wall time once the clock is set
  (`I (21:42:07.123 8477) wifi: got ip ...`; before that, the plain
  `I (8477) ...`), and copies the line into a 4 KB ring in RTC memory.
- **The RAM ring** survives deep sleep and a crash reset (RTC_NOINIT). It's
  written to `log` when half full, every 30 s, before deep sleep, restart
  and ship mode, and on the boot after a crash (the lines from just before
  it, under the boot number they were logged in). A power loss clears it,
  so up to 30 s can be lost then. If it fills faster than it drains, the
  overflow is counted and a "lines lost" line is written.
- **Format:** a ring of 4 KB sectors. Each sector starts with a header
  (magic, sector sequence); each record has a sequence number, boot
  number, uptime, UTC time in ms (0 before the clock is set), level,
  length and CRC, padded to 16 bytes (works under flash encryption). The
  oldest sector is erased when the ring wraps. A torn write fails its CRC
  and is skipped; nothing is written after it in that sector.
- **Size:** 256 KB holds roughly 3,000 lines, a few dozen boots. A boot
  with Wi-Fi logs 100 to 150 lines, most of them from the Wi-Fi driver. Wear: each sector is erased once per
  trip round the ring.
- **RTC memory:** the ring takes 4 KB of the C6's 16 KB LP SRAM (the last
  frame takes 4.7 KB); 7 KB is left.

### Reading it

On the unit (CLI, no reset; `sys log` still sets the log level):

| Command | Shows |
|---|---|
| `log` | flash used, lines, boots held, this boot, RAM waiting, lost |
| `log show [n]` | the last n lines (40) |
| `log dump` | every line in flash, oldest first |
| `log boot [n]` | one boot (default: the one before this, e.g. before a crash) |
| `log flush` | write the RAM ring to flash now |
| `log erase` | erase the flash log |

Off the chip (resets the unit; close the monitor first):

- `scripts/logs.sh` reads the partition, saves it as
  `firmware/crash/log-<date>.bin` and prints it.
- `scripts/logs.sh show <file> [--boot N | --last-boot] [--tail N] [--utc]`
  prints a saved one again. Times are local; lines from before the clock
  was set get a time worked out from later in the same boot, marked `~`.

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
| user | a locked unit (release builds, or once secure boot is on) | `system info`, `bus`, `wifi`, `config` (show only), `setup`, `shutdown`, `unlock` |
| diag | after `unlock <cli_pw>` | logs, core dump, partitions, factory data (secrets as set/not set), sensors, display tests, `config set` |
| dev | dev builds | everything |

`lock` drops back to user. Dev builds start at dev, and a bare `unlock`
returns there.

## Moving a unit to this layout

The old layout (single 1.5 MB app at 0x10000, `nvs` at 0x9000) is
incompatible. Once per unit, from `firmware/`:

1. `rm xiao/sdkconfig` so the new `sdkconfig.defaults` apply.
2. `./scripts/flash.sh --erase`. On a unit already on this layout it backs
   up and restores settings and factory data around the erase. On the old
   layout there's nothing it can read, so put `STOP_CODE` (and Wi-Fi, API
   key) in `secrets.h` first, or the unit boots into setup mode.
3. If the unit had no factory data: quit the monitor (`Ctrl+]`), then
   `./scripts/provision.sh proto --api-key <token>` (or `revA`).
4. Reset in the monitor and check: the boot log says
   `factory: board proto, api key set`, and `system info`, `flash partitions` and
   `flash factory` look right.

Notes from moving the prototype (2026-12-28):

- The USB console drops and reconnects on every reset, so the monitor
  misses the first boot lines. `system info` shows the same facts.
- esptool prints the C6's 8-byte 802.15.4 address as `MAC:`. The Wi-Fi MAC
  is `BASE MAC:`, which is what `provision.sh` records.
