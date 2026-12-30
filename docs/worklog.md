# Worklog

Newest first. What changed, what was learned, what's next.

## 2026-12-29

**Core dumps** ([FLASH.md](FLASH.md#core-dump))

- `flash coredump` now shows the panic reason, task, PC, RA, SP, mcause
  (decoded) and mtval, whether the dump is from this build, and the code
  addresses on the crashed task's stack.
- `sys crash <type>` (dev builds only): abort, assert, load, store,
  illegal, stack, hang, intwdt.
- A hang now panics: task watchdog panic on (5 s), so it leaves a dump.
- Boot log warns after a crash; `sys info` shows the last reset reason.
- `scripts/coredump.sh` rewritten: pulls the dump off the unit into
  `firmware/crash/` (gitignored) with a text report, `show` and `gdb` for
  saved dumps, `erase`. Picks the matching ELF by hash and refuses to
  guess.
- `scripts/addr2line.sh`: paste `flash coredump` output or a backtrace,
  get function, file and line, with the ELF picked from the `app` hash.
- `flash.sh` now keeps each build's ELF too (it didn't, only
  `build_xiao.sh` did), named by hash so dirty builds don't overwrite each
  other. The firmware records 16 hex digits of the ELF hash, up from 9.
- Builds clean in dev and release; `sys crash` isn't in the release
  image. Not yet run on the proto.

**Unit backup and restore**

- `scripts/unit_data.sh`: `backup` reads `nvs` and `fctry` over USB into
  `firmware/factory/backups/<mac>/` as CSVs of every key (Wi-Fi, API key,
  stop, serial, board, passwords) plus the raw images. `restore` writes
  them back from the CSVs, copies settings to another unit, or writes a
  hand-written settings file (setup without the portal).
- `scripts/nvs_export.py`: NVS image to the CSV format
  `esp_idf_nvs_partition_gen` reads. Round trip tested on the host.
- `flash.sh --erase` now backs up before the erase and restores after,
  so an erase no longer loses the stop code and Wi-Fi.

**Next**

- Run every `sys crash` type on the proto and check the decode.
- Run `unit_data.sh backup`, `flash.sh --erase` and `restore` on the proto.

## 2026-12-28

**Repo hygiene**

- Scrubbed personal data from the whole history: the real stop code, its
  route and destination are now a placeholder stop (12345, the 38 to
  Salesforce Transit Center) in the README, setup guide, tests, sample 511
  responses (including the gzip fixtures) and commit messages.
- Commit author email moved to the GitHub noreply address on munink and the
  other public repos (fretListener-public, jetson-stm32-pan-tracker,
  reprise). Rewritten with git-filter-repo and force-pushed, so commit
  hashes before today changed.
- API key and Wi-Fi password were never committed (`secrets.h` is
  gitignored). Global git email is now the noreply address.

**Flash map** ([FLASH.md](FLASH.md))

- Custom partition table at 0x10000 (room for a bigger bootloader once
  secure boot is on): `nvs` 24 KB, `otadata`, read-only `fctry` 12 KB, two
  1.75 MB OTA slots, `coredump` 128 KB, `log` 256 KB.
- OTA rollback on; the first good fetch confirms a new image.
- Core dumps to flash; `flash coredump` summarizes, `scripts/coredump.sh`
  decodes on the host. `build_xiao.sh` keeps one ELF per version and warns
  at 90% of the OTA slot (the app is 1.27 MB, 28% free).
- Wi-Fi driver NVS off: credentials only live in our settings, so a factory
  reset really clears them.
- Security plan written down (signed images, secure boot, flash encryption,
  NVS encryption, release builds), none of it enabled yet.

**Factory data and board ID**

- `fctry` holds the board ID, a default 511 key and the setup and unlock
  passwords. `scripts/provision.sh` writes it once per unit and records
  each unit in `firmware/factory/units.csv` (gitignored).
- Board ID from `CONFIG_MUNINK_BOARD` (`proto` today), checked against the
  unit's `fctry` at boot. No hardware change, so it works on the prototype
  and on rev A as built.

**CLI**

- Commands in tables grouped by module (`sys`, `flash`), each row with a
  level: user (locked), diag (after `unlock <password>`), dev (dev builds).
  Hidden rows act as unknown commands. New: `sys info`, `flash part`,
  `flash coredump`, `flash fctry`, `unlock`, `lock`.

**Prototype moved to the new layout**

- Erased, flashed `718f134`, provisioned as `proto`. Verified: partition
  table, `fctry` loaded, board match, running `ota_0` (valid), Wi-Fi,
  arrivals, partial refresh 480 ms, lock / unlock / diag / dev.

**Learned**

- The C6 USB console reconnects on every reset, so the monitor misses the
  first boot lines.
- An open serial monitor holds the port: `provision.sh` failed silently
  behind it. Fixed to show esptool's error and print each step.
- esptool's `MAC:` on the C6 is the 8-byte 802.15.4 address; the Wi-Fi MAC
  is `BASE MAC:`. `provision.sh` records that now.
- Erasing the chip wipes the stop code too: keep `STOP_CODE` in `secrets.h`
  so a dev unit skips setup.

**Next**

- Rev A (in the mail): board port and drivers (LIS2DW12, BQ25180, MAX17048,
  TMP1075), build with `CONFIG_MUNINK_BOARD="revA"`, bring-up checklist.
- OTA download and signed images, flash log, crash counting and safe mode,
  WPA2 on the setup hotspot.
