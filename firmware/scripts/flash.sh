#!/usr/bin/env bash
# Build, flash a unit over USB, then open the serial monitor (Ctrl+] quits).
# Usage: ./flash.sh [--board proto|revA] [--force] [--erase] [port]
#   --board  proto (XIAO prototype) or revA (the custom board). Leave it off
#            and the board comes from the unit's factory data (the "board"
#            key provision.sh wrote), so the build always matches the unit.
#            revA builds in xiao/build_revA with xiao/sdkconfig.revA, so the
#            two never share a build.
#   --force  flash --board even if the unit's factory data names another
#            board (for moving a unit to a new board ID on purpose)
#   port     default: ESPPORT, else the C6's USB port (waits up to 20 s
#            for it to appear, scripts/find_port.sh)
#
# A unit with no factory data (blank, or not provisioned yet) needs --board.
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

PART_OFFSET=0x10000      # CONFIG_PARTITION_TABLE_OFFSET

erase=()
board=""
force=0
port="${ESPPORT:-}"
while [[ $# -gt 0 ]]; do
    case "$1" in
        --erase) erase=(erase-flash); shift ;;
        --board) board="$2"; shift 2 ;;
        --force) force=1; shift ;;
        *)       port="$1"; shift ;;
    esac
done

# The unit's board ID from its factory data, or nothing (blank, not
# provisioned, or unreachable). Tries the old partition name too.
unit_board() {
    local tmp p out
    tmp="$(mktemp -d)"
    for p in factory fctry; do
        if python "$IDF_PATH/components/partition_table/parttool.py" \
                ${port:+--port "$port"} --partition-table-offset "$PART_OFFSET" \
                read_partition --partition-name "$p" --output "$tmp/f.bin" >/dev/null 2>&1; then
            out="$(python ../scripts/nvs_export.py "$tmp/f.bin" 2>/dev/null |
                   awk -F, '$1 == "board" && $2 == "data" {print $4; exit}')"
            [[ -n "$out" ]] && { echo "$out"; break; }
        fi
    done
    rm -rf "$tmp"
}

# Find the unit's port first: without one, every esptool step scans all
# the machine's serial ports, which is slow and looks like a hang
source ../scripts/find_port.sh
find_port || exit 1

echo "reading the unit's board ID (close any serial monitor first)..."
found="$(unit_board)"
if [[ -n "$found" ]]; then
    echo "unit is board: $found"
    if [[ -z "$board" ]]; then
        board="$found"
    elif [[ "$board" != "$found" && $force -eq 0 ]]; then
        echo "--board $board, but this unit's factory data says $found." >&2
        echo "Flashing the wrong build drives the wrong pins. Stopping." >&2
        echo "(--force flashes it anyway.)" >&2
        exit 1
    fi
elif [[ -z "$board" ]]; then
    echo "Can't read a board ID from this unit (blank, not provisioned, or the" >&2
    echo "port is busy). Pass --board proto or --board revA." >&2
    exit 1
else
    echo "no board ID on the unit; flashing --board $board as asked"
fi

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
