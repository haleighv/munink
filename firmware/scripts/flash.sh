#!/usr/bin/env bash
# Build, flash the XIAO over USB, then open the serial monitor (Ctrl+] quits).
# Usage: ./flash.sh [--erase] [port]   (default: ESPPORT, else auto-detect)
#
# Flashes the bootloader, partition table, otadata and the app into ota_0.
# Settings (nvs) and factory data (fctry) are left alone. --erase wipes the
# whole chip first: needed once when the partition table changes (see
# docs/FLASH.md); afterwards run setup again and scripts/provision.sh.
set -euo pipefail
cd "$(dirname "$0")/.."
source scripts/idf_env.sh
cd xiao

erase=()
if [[ "${1:-}" == "--erase" ]]; then
    erase=(erase-flash)
    shift
fi

port="${1:-${ESPPORT:-}}"
port_args=()
[[ -z "$port" ]] || port_args=(-p "$port")

idf.py build
../scripts/keep_elf.sh                  # for decoding core dumps later
idf.py ${port_args[@]+"${port_args[@]}"} ${erase[@]+"${erase[@]}"} flash monitor
