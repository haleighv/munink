#!/usr/bin/env bash
# Build the munink firmware.
# Usage: ./build_xiao.sh [--board proto|revA]
#   proto (default): XIAO ESP32C6 prototype, xiao/build
#   revA: the custom board, xiao/build_revA with xiao/sdkconfig.revA
# flash.sh picks the board from the unit itself; this only builds.
set -euo pipefail
cd "$(dirname "$0")/.."
source scripts/idf_env.sh
cd xiao

board=proto
[[ "${1:-}" == "--board" ]] && board="${2:-}"
case "$board" in
    proto) bargs=(); build_dir=build ;;
    revA)  bargs=(-B build_revA -D SDKCONFIG=sdkconfig.revA
                  -D "SDKCONFIG_DEFAULTS=sdkconfig.defaults;sdkconfig.defaults.revA")
           build_dir=build_revA ;;
    *)     echo "--board proto or revA" >&2; exit 1 ;;
esac

idf.py ${bargs[@]+"${bargs[@]}"} build

# Warn before the app outgrows its OTA slot (1.75 MB, partitions.csv);
# the build itself fails only once it doesn't fit at all
slot=$((0x1C0000))
size=$(wc -c < "$build_dir/munink.bin")
pct=$((size * 100 / slot))
echo "$board: app ${size} bytes, ${pct}% of the ${slot}-byte OTA slot"
if (( pct >= 90 )); then
    echo "WARNING: app is at ${pct}% of its OTA slot (docs/FLASH.md)" >&2
fi

# Keep this build's ELF for decoding core dumps later
BUILD_DIR="$build_dir" ../scripts/keep_elf.sh
