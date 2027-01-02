#!/usr/bin/env bash
# Pull the flash log off a unit over USB and print it.
#
# Usage:
#   ./logs.sh [pull] [-p port] [logs.py options]   read the "log" partition,
#                                                 save it, print it
#   ./logs.sh show <log.bin> [logs.py options]     print a saved one again
#
#   -p  serial port (default: ESPPORT, else auto-detect)
#   logs.py options: --boot N, --last-boot, --tail N, --utc
#
# Close the serial monitor first: it holds the port. Reading resets the
# unit (esptool takes it into the bootloader); it restarts afterwards.
# The unit writes what's still in RAM to flash before a reset, but a
# crash reset saves it on the next boot instead, so pull after it's back.
#
# "pull" saves the raw partition in firmware/crash/ (gitignored), named by
# date and time: firmware/crash/log-20270101-2142.bin
#
# On the unit itself, the CLI shows the same lines: log show, log dump,
# log boot.
set -euo pipefail
cd "$(dirname "$0")/.."
fw="$PWD"
source scripts/idf_env.sh

usage() { sed -n '2,12p' "$0" | sed 's/^# \{0,1\}//'; exit 2; }

cmd="pull"
case "${1:-}" in
    pull|show) cmd="$1"; shift ;;
    -h|--help) usage ;;
esac

if [[ "$cmd" == "show" ]]; then
    [[ $# -ge 1 && "$1" != -* ]] || usage
    bin="$1"; shift
    exec python3 "$fw/scripts/logs.py" "$bin" "$@"
fi

port="${ESPPORT:-}"
if [[ "${1:-}" == "-p" ]]; then
    port="$2"; shift 2
fi
port_args=()
[[ -z "$port" ]] || port_args=(--port "$port")

# Offset and size from the partition table, so this follows any change there
read -r offset size < <(awk -F, '$1 ~ /^log *$/ { gsub(/ /, ""); print $4, $5 }' xiao/partitions.csv)
[[ -n "${offset:-}" ]] || { echo "no log partition in xiao/partitions.csv" >&2; exit 1; }

mkdir -p crash
bin="crash/log-$(date +%Y%m%d-%H%M).bin"
python3 -m esptool --chip esp32c6 ${port_args[@]+"${port_args[@]}"} read-flash "$offset" "$size" "$bin"
echo "saved $fw/$bin"
python3 "$fw/scripts/logs.py" "$bin" "$@"
