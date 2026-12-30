#!/usr/bin/env bash
# Back up a unit's settings and factory data over USB, and write them back
# (to the same unit after an erase, or to another unit).
#
# Usage:
#   ./unit_data.sh backup  [-p port]
#   ./unit_data.sh show    [dir|mac]
#   ./unit_data.sh restore [-p port] [--from dir|mac] [--settings file]
#                          [--fctry | --no-fctry]
#
# backup   Reads the nvs (settings) and fctry (factory data) partitions,
#          saves the raw images and a CSV of every key, in plain text:
#            firmware/factory/backups/<mac>/<date>-<time>/
#              settings.csv  Wi-Fi SSID and password, API key, stop, serial
#              fctry.csv     board, factory API key, setup and unlock passwords
#              nvs.bin, fctry.bin, unit.txt (MAC, date)
#          and points firmware/factory/backups/<mac>/latest at it.
# show     Prints a backup (default: the newest one of any unit).
# restore  Builds fresh partition images from the CSVs and writes them.
#          Default source: this unit's latest backup. Writes settings and,
#          for the same unit, factory data too.
#   --from      a backup folder, or a MAC (its latest backup). Restoring
#               another unit's backup copies its settings only, because
#               factory data holds per-unit keys and passwords. Add
#               --fctry to copy that too.
#   --settings  a settings CSV you wrote by hand (format: docs/FLASH.md),
#               to set up a unit over USB without the setup portal.
#
# Close the serial monitor first: it holds the port. Everything is saved
# under firmware/factory/ (gitignored) in plain text, secrets included.
# Keep that folder off anything shared.
set -euo pipefail
cd "$(dirname "$0")/.."
fw="$PWD"
source scripts/idf_env.sh

PART_OFFSET=0x10000      # CONFIG_PARTITION_TABLE_OFFSET
NVS_SIZE=0x6000          # partitions.csv
FCTRY_SIZE=0x3000
backups="$fw/factory/backups"

usage() { sed -n '2,31p' "$0" | sed 's/^# \{0,1\}//'; exit 2; }

cmd="${1:-}"
[[ "$cmd" == "backup" || "$cmd" == "show" || "$cmd" == "restore" ]] || usage
shift

port="${ESPPORT:-}"
from=""
settings=""
fctry_mode="auto"
show_arg=""
while [[ $# -gt 0 ]]; do
    case "$1" in
        -p|--port)  port="$2"; shift 2 ;;
        --from)     from="$2"; shift 2 ;;
        --settings) settings="$2"; shift 2 ;;
        --fctry)    fctry_mode="yes"; shift ;;
        --no-fctry) fctry_mode="no"; shift ;;
        -h|--help)  usage ;;
        -*)         usage ;;
        *)          show_arg="$1"; shift ;;
    esac
done

port_args=()
[[ -z "$port" ]] || port_args=(--port "$port")
parttool=(python "$IDF_PATH/components/partition_table/parttool.py"
          ${port_args[@]+"${port_args[@]}"} --partition-table-offset "$PART_OFFSET")

# Wi-Fi MAC of the unit on the port, lowercase with colons
read_mac() {
    local out mac
    if ! out="$(python -m esptool ${port_args[@]+"${port_args[@]}"} read-mac 2>&1)"; then
        echo "$out" >&2
        echo "Couldn't reach the unit. Close the serial monitor (it holds the port)," >&2
        echo "check the cable, or pass -p /dev/cu.usbmodem..." >&2
        exit 1
    fi
    # The C6 prints its 802.15.4 address as "MAC:"; the Wi-Fi MAC is "BASE MAC:"
    mac="$(awk '/^BASE MAC:/ {print $3; exit}' <<<"$out")"
    [[ -n "$mac" ]] || mac="$(awk '/^MAC:/ {print $2; exit}' <<<"$out")"
    [[ -n "$mac" ]] || { echo "no MAC in esptool output" >&2; exit 1; }
    tr 'A-F' 'a-f' <<<"$mac"
}

# A backup folder from a folder path or a MAC
resolve_backup() {
    local arg="$1"
    if [[ -d "$arg" ]]; then
        (cd "$arg" && pwd)
    elif [[ -d "$backups/$arg/latest" ]]; then
        (cd "$backups/$arg/latest" && pwd -P)
    else
        echo "no backup at '$arg' (a folder, or a MAC with a backup)" >&2
        exit 1
    fi
}

show_backup() {
    local d="$1"
    echo "== ${d#"$fw/"}"
    [[ -f "$d/unit.txt" ]] && cat "$d/unit.txt"
    for f in settings.csv fctry.csv; do
        [[ -f "$d/$f" ]] || continue
        echo "-- $f"
        # key = value, without the CSV header and type columns
        python3 -c '
import csv, sys
ns = ""
for row in list(csv.reader(open(sys.argv[1])))[1:]:
    if row[1] == "namespace":
        ns = row[0]
    else:
        print(f"  {ns}:{row[0]} = {row[3]}")
' "$d/$f"
    done
}

case "$cmd" in
backup)
    mac="$(read_mac)"
    dir="$backups/$mac/$(date +%Y%m%d-%H%M%S)"
    mkdir -p "$dir"
    echo "unit $mac: reading settings and factory data..."
    for p in nvs fctry; do
        if ! out="$("${parttool[@]}" read_partition --partition-name "$p" \
                    --output "$dir/$p.bin" 2>&1)"; then
            echo "$out" >&2
            exit 1
        fi
    done
    python "$fw/scripts/nvs_export.py" "$dir/nvs.bin" > "$dir/settings.csv"
    python "$fw/scripts/nvs_export.py" "$dir/fctry.bin" > "$dir/fctry.csv"
    printf 'mac %s\ndate %s\n' "$mac" "$(date '+%F %T')" > "$dir/unit.txt"
    ln -sfn "$(basename "$dir")" "$backups/$mac/latest"
    show_backup "$dir"
    echo
    echo "saved: ${dir#"$fw/"}"
    ;;

show)
    if [[ -n "$show_arg" ]]; then
        d="$(resolve_backup "$show_arg")"
    else
        d="$(ls -dt "$backups"/*/2* 2>/dev/null | head -1 || true)"
        [[ -n "$d" ]] || { echo "no backups yet" >&2; exit 1; }
    fi
    show_backup "$d"
    ;;

restore)
    mac="$(read_mac)"
    src=""
    if [[ -n "$from" ]]; then
        src="$(resolve_backup "$from")"
    elif [[ -z "$settings" ]]; then
        src="$(resolve_backup "$mac")"
    fi

    # Settings: a hand-written CSV wins over the backup's
    settings_csv="${settings:-${src:+$src/settings.csv}}"
    [[ -f "$settings_csv" ]] || { echo "no settings CSV: $settings_csv" >&2; exit 1; }

    # Factory data: same unit yes, another unit only with --fctry
    src_mac=""
    [[ -n "$src" && -f "$src/unit.txt" ]] && src_mac="$(awk '/^mac / {print $2}' "$src/unit.txt")"
    write_fctry=0
    case "$fctry_mode" in
        yes)  write_fctry=1 ;;
        no)   write_fctry=0 ;;
        auto) [[ -n "$src" && "$src_mac" == "$mac" ]] && write_fctry=1 ;;
    esac
    if (( write_fctry )) && [[ -z "$src" || ! -f "$src/fctry.csv" ]]; then
        echo "--fctry needs a backup to copy factory data from (--from)" >&2
        exit 1
    fi
    if (( write_fctry )) && [[ -n "$src_mac" && "$src_mac" != "$mac" ]]; then
        echo "WARNING: copying factory data from $src_mac to $mac: both units will"
        echo "share one API key and the same passwords."
    fi

    work="$(mktemp -d)"
    trap 'rm -rf "$work"' EXIT
    python -m esp_idf_nvs_partition_gen generate "$settings_csv" "$work/nvs.bin" "$NVS_SIZE" >/dev/null
    echo "unit $mac: writing settings from ${settings_csv#"$fw/"}"
    "${parttool[@]}" write_partition --partition-name nvs --input "$work/nvs.bin" >/dev/null
    if (( write_fctry )); then
        python -m esp_idf_nvs_partition_gen generate "$src/fctry.csv" "$work/fctry.bin" "$FCTRY_SIZE" >/dev/null
        echo "unit $mac: writing factory data from ${src#"$fw/"}"
        # fctry is read-only for the app, so the host tool needs the override
        "${parttool[@]}" write_partition --partition-name fctry --input "$work/fctry.bin" \
            --ignore-readonly >/dev/null
    else
        echo "factory data left as is"
    fi
    echo "done. Reset the unit to load it."
    ;;
esac
