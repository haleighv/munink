#!/usr/bin/env bash
# Build the XIAO ESP32C6 firmware.
set -euo pipefail
cd "$(dirname "$0")/.."
source scripts/idf_env.sh
cd xiao

idf.py build

# Warn before the app outgrows its OTA slot (1.75 MB, partitions.csv);
# the build itself fails only once it doesn't fit at all
slot=$((0x1C0000))
size=$(wc -c < build/munink.bin)
pct=$((size * 100 / slot))
echo "app ${size} bytes, ${pct}% of the ${slot}-byte OTA slot"
if (( pct >= 90 )); then
    echo "WARNING: app is at ${pct}% of its OTA slot (docs/FLASH.md)" >&2
fi

# Keep the ELF of every version: decoding a core dump needs the exact ELF
# of the firmware that crashed (scripts/coredump.sh)
ver=$(git describe --always --dirty 2>/dev/null || echo unknown)
mkdir -p ../elf
cp build/munink.elf "../elf/munink-${ver}.elf"
