#!/usr/bin/env bash
# Build, flash the XIAO over USB, then open the serial monitor (Ctrl+] quits).
# Usage: ./flash.sh [--erase] [port]   (default: ESPPORT, else auto-detect)
#
# Flashes the bootloader, partition table, otadata and the app into ota_0.
# Settings (nvs) and factory data (fctry) are left alone.
#
# --erase wipes the whole chip first (a clean start, or a partition table
# change: docs/FLASH.md). It backs up settings and factory data first
# (scripts/unit_data.sh) and writes them back after, so the unit comes back
# set up. If the backup fails (a blank chip), it says so and carries on.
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

ud_port=()
[[ -z "$port" ]] || ud_port=(-p "$port")

idf.py build
../scripts/keep_elf.sh                  # for decoding core dumps later

backed_up=0
if [[ ${#erase[@]} -gt 0 ]]; then
    if ../scripts/unit_data.sh backup ${ud_port[@]+"${ud_port[@]}"}; then
        backed_up=1
    else
        echo "No backup (blank chip?). Settings and factory data will be gone." >&2
        read -r -p "Erase anyway? [y/N] " ans
        [[ "$ans" == "y" || "$ans" == "Y" ]] || exit 1
    fi
fi

idf.py ${port_args[@]+"${port_args[@]}"} ${erase[@]+"${erase[@]}"} flash

if (( backed_up )); then
    ../scripts/unit_data.sh restore ${ud_port[@]+"${ud_port[@]}"}
fi

idf.py ${port_args[@]+"${port_args[@]}"} monitor
