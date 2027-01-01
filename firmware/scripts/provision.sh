#!/usr/bin/env bash
# Write a unit's factory data (the read-only "factory" partition) over USB.
# Run once per unit; "idf.py flash" and OTA updates leave it alone, but
# "idf.py erase-flash" wipes it.
#
# Usage: ./provision.sh <board> [options]
#   board            proto | revA   (must match CONFIG_MUNINK_BOARD)
#   --port PORT      serial port (default: ESPPORT, else auto-detect)
#   --api-key KEY    511.org token for this unit (default: MUNINK_API_KEY)
#   --setup-pw PW    setup access point password (default: random)
#   --cli-pw PW      "unlock" password (default: random)
#   --dry-run        build the image and print it, don't flash or record
#
# Each run appends a row to firmware/factory/units.csv (gitignored): MAC,
# board, and the secrets, so you can find, rotate or revoke a unit's key.
# Layout and key list: docs/FLASH.md.
set -euo pipefail
cd "$(dirname "$0")/.."
source scripts/idf_env.sh

PART_OFFSET=0x10000      # CONFIG_PARTITION_TABLE_OFFSET
FACTORY_SIZE=0x3000        # partitions.csv

usage() { sed -n '2,15p' "$0" | sed 's/^# \{0,1\}//'; exit 1; }

board="${1:-}"
[[ "$board" == "proto" || "$board" == "revA" ]] || usage
shift

port="${ESPPORT:-}"
api_key="${MUNINK_API_KEY:-}"
setup_pw=""
cli_pw=""
dry_run=0
while [[ $# -gt 0 ]]; do
    case "$1" in
        --port)     port="$2"; shift 2 ;;
        --api-key)  api_key="$2"; shift 2 ;;
        --setup-pw) setup_pw="$2"; shift 2 ;;
        --cli-pw)   cli_pw="$2"; shift 2 ;;
        --dry-run)  dry_run=1; shift ;;
        *)          usage ;;
    esac
done

# Random passwords: letters and digits, no look-alikes (0/O, 1/l/I)
gen_pw() {
    python3 -c "import secrets; a='abcdefghijkmnpqrstuvwxyz23456789'; print(''.join(secrets.choice(a) for _ in range($1)))"
}
[[ -n "$setup_pw" ]] || setup_pw="$(gen_pw 12)"
[[ -n "$cli_pw" ]]   || cli_pw="$(gen_pw 16)"

if (( ${#setup_pw} < 8 || ${#setup_pw} > 63 )); then
    echo "setup password must be 8 to 63 characters (WPA2)" >&2
    exit 1
fi
if [[ -z "$api_key" ]]; then
    echo "no API key: pass --api-key or set MUNINK_API_KEY (the unit will need one from setup)" >&2
fi

work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT

# NVS CSV: key,type,encoding,value. The namespace row comes first.
{
    echo "key,type,encoding,value"
    echo "factory,namespace,,"
    echo "board,data,string,$board"
    [[ -z "$api_key" ]] || echo "api_key,data,string,$api_key"
    echo "setup_pw,data,string,$setup_pw"
    echo "cli_pw,data,string,$cli_pw"
} > "$work/factory.csv"

echo "building the factory image for board $board..."
python -m esp_idf_nvs_partition_gen generate "$work/factory.csv" "$work/factory.bin" "$FACTORY_SIZE" >/dev/null

if (( dry_run )); then
    sed -E 's/^(api_key|setup_pw|cli_pw),data,string,.*/\1,data,string,(hidden)/' "$work/factory.csv"
    echo "image: $(wc -c < "$work/factory.bin") bytes (not flashed)"
    exit 0
fi

port_args=()
[[ -z "$port" ]] || port_args=(--port "$port")

echo "reading the unit's MAC..."
if ! esp_out="$(python -m esptool ${port_args[@]+"${port_args[@]}"} read-mac 2>&1)"; then
    echo "$esp_out" >&2
    echo "couldn't reach the unit. Close the serial monitor (it holds the port)," >&2
    echo "check the USB cable, or pass --port /dev/cu.usbmodem..." >&2
    exit 1
fi
# The C6 prints its 8-byte 802.15.4 address as "MAC:"; the Wi-Fi MAC (what
# the router and "config" show) is "BASE MAC:". Older chips only print "MAC:".
mac="$(echo "$esp_out" | awk '/^BASE MAC:/ {print $3; exit}')"
[[ -n "$mac" ]] || mac="$(echo "$esp_out" | awk '/^MAC:/ {print $2; exit}')"
echo "unit ${mac:-unknown MAC}, board $board"

# The factory partition is flagged read-only for the app, so the host tool needs the override
python "$IDF_PATH/components/partition_table/parttool.py" ${port_args[@]+"${port_args[@]}"} \
    --partition-table-offset "$PART_OFFSET" \
    write_partition --partition-name factory --input "$work/factory.bin" --ignore-readonly

mkdir -p factory
[[ -f factory/units.csv ]] || echo "date,mac,board,api_key,setup_pw,cli_pw" > factory/units.csv
echo "$(date +%F),${mac:-unknown},$board,$api_key,$setup_pw,$cli_pw" >> factory/units.csv

echo "done. setup password: $setup_pw   unlock password: $cli_pw"
echo "recorded in firmware/factory/units.csv; reset the unit to load it"
