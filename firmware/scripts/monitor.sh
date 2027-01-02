#!/usr/bin/env bash
# Open the serial monitor without flashing (Ctrl+] quits). Attaches to the
# running unit without resetting it, so the CLI and its state are as they
# were; press Enter for a prompt.
# Usage: ./monitor.sh [--board proto|revA] [--reset] [port]
#   --board  which build's ELF decodes panic backtraces (default proto).
#            Pick the one the unit runs, or the addresses decode as nonsense.
#   --reset  reset the unit on attach, to see it boot
set -euo pipefail
cd "$(dirname "$0")/.."
source scripts/idf_env.sh
cd xiao

board=proto
port="${ESPPORT:-}"
reset=(--no-reset)
while [[ $# -gt 0 ]]; do
    case "$1" in
        --board) board="$2"; shift 2 ;;
        --reset) reset=(); shift ;;
        *)       port="$1"; shift ;;
    esac
done
case "$board" in
    proto) bargs=() ;;
    revA)  bargs=(-B build_revA -D SDKCONFIG=sdkconfig.revA
                  -D "SDKCONFIG_DEFAULTS=sdkconfig.defaults;sdkconfig.defaults.revA") ;;
    *)     echo "--board proto or revA" >&2; exit 1 ;;
esac

# Without a port, idf.py finds one by probing with esptool, which resets
# the chip. Pick the C6's USB port ourselves instead.
if [[ -z "$port" ]]; then
    port=$(ls /dev/cu.usbmodem* /dev/ttyACM* 2>/dev/null | head -n 1 || true)
fi

if [[ -n "$port" ]]; then
    idf.py ${bargs[@]+"${bargs[@]}"} -p "$port" monitor ${reset[@]+"${reset[@]}"}
else
    idf.py ${bargs[@]+"${bargs[@]}"} monitor ${reset[@]+"${reset[@]}"}
fi
