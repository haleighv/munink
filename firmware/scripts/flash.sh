#!/usr/bin/env bash
# Build, flash a unit over USB, then open the serial monitor (Ctrl+] quits).
# Usage: ./flash.sh [--board proto|revA] [--erase] [port]
#   --board  proto (XIAO prototype, default) or revA (the custom board).
#            revA builds in xiao/build_revA with xiao/sdkconfig.revA, so the
#            two never share a build.
#   port     default: ESPPORT, else auto-detect
#
# Flashes the bootloader, partition table, otadata and the app into ota_0.
# Settings (nvs) and factory data (factory) are left alone.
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
board=proto
port="${ESPPORT:-}"
while [[ $# -gt 0 ]]; do
    case "$1" in
        --erase) erase=(erase-flash); shift ;;
        --board) board="$2"; shift 2 ;;
        *)       port="$1"; shift ;;
    esac
done

case "$board" in
    proto) bargs=(); build_dir=build ;;
    revA)  bargs=(-B build_revA -D SDKCONFIG=sdkconfig.revA
                  -D "SDKCONFIG_DEFAULTS=sdkconfig.defaults;sdkconfig.defaults.revA")
           build_dir=build_revA ;;
    *)     echo "--board proto or revA" >&2; exit 1 ;;
esac

port_args=()
[[ -z "$port" ]] || port_args=(-p "$port")

ud_port=()
[[ -z "$port" ]] || ud_port=(-p "$port")

idf.py ${bargs[@]+"${bargs[@]}"} build
BUILD_DIR="$build_dir" ../scripts/keep_elf.sh     # for decoding core dumps later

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

idf.py ${bargs[@]+"${bargs[@]}"} ${port_args[@]+"${port_args[@]}"} ${erase[@]+"${erase[@]}"} flash

if (( backed_up )); then
    ../scripts/unit_data.sh restore ${ud_port[@]+"${ud_port[@]}"}
fi

idf.py ${bargs[@]+"${bargs[@]}"} ${port_args[@]+"${port_args[@]}"} monitor
