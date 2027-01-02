#!/usr/bin/env bash
# Open the serial monitor without flashing (Ctrl+] quits).
# Usage: ./monitor.sh [--board proto|revA] [port]
#   --board  which build's ELF decodes panic backtraces (default proto).
#            Pick the one the unit runs, or the addresses decode as nonsense.
set -euo pipefail
cd "$(dirname "$0")/.."
source scripts/idf_env.sh
cd xiao

board=proto
port="${ESPPORT:-}"
while [[ $# -gt 0 ]]; do
    case "$1" in
        --board) board="$2"; shift 2 ;;
        *)       port="$1"; shift ;;
    esac
done
case "$board" in
    proto) bargs=() ;;
    revA)  bargs=(-B build_revA -D SDKCONFIG=sdkconfig.revA
                  -D "SDKCONFIG_DEFAULTS=sdkconfig.defaults;sdkconfig.defaults.revA") ;;
    *)     echo "--board proto or revA" >&2; exit 1 ;;
esac

if [[ -n "$port" ]]; then
    idf.py ${bargs[@]+"${bargs[@]}"} -p "$port" monitor
else
    idf.py ${bargs[@]+"${bargs[@]}"} monitor
fi
