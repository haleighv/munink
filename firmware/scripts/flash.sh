#!/usr/bin/env bash
# Build, flash the XIAO over USB, then open the serial monitor (Ctrl+] quits).
# Usage: ./flash.sh [port]   (default: ESPPORT, else idf.py auto-detects)
set -euo pipefail
cd "$(dirname "$0")/.."
source scripts/idf_env.sh
cd xiao

port="${1:-${ESPPORT:-}}"
if [[ -n "$port" ]]; then
    idf.py -p "$port" build flash monitor
else
    idf.py build flash monitor
fi
