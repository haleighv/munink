#!/usr/bin/env bash
# Open the serial monitor without flashing (Ctrl+] quits).
# Usage: ./monitor.sh [port]
set -euo pipefail
cd "$(dirname "$0")/.."
source scripts/idf_env.sh
cd xiao

port="${1:-${ESPPORT:-}}"
if [[ -n "$port" ]]; then
    idf.py -p "$port" monitor
else
    idf.py monitor
fi
