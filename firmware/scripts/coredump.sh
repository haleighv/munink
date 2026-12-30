#!/usr/bin/env bash
# Pull, decode and inspect core dumps.
#
# Usage:
#   ./coredump.sh [pull] [-p port] [-e elf]   read the dump from the unit,
#                                            save it, decode it
#   ./coredump.sh show <dump.bin> [-e elf]    decode a saved dump again
#   ./coredump.sh gdb  <dump.bin> [-e elf]    open a saved dump in gdb
#   ./coredump.sh erase [-p port]             clear the dump on the unit
#
#   -p  serial port (default: ESPPORT, else auto-detect)
#   -e  the ELF of the firmware that crashed. Default: whichever ELF in
#       xiao/build/ or firmware/elf/ matches the hash recorded in the dump
#       (build_xiao.sh keeps one per build). The wrong ELF decodes to
#       nonsense, so this refuses to guess.
#
# Close the serial monitor first: it holds the port.
#
# "pull" saves the raw dump and a text report side by side in
# firmware/crash/ (gitignored), named by date and time:
#   firmware/crash/20261229-0915.bin   the dump, for show and gdb later
#   firmware/crash/20261229-0915.txt   crashed task, registers, backtrace
#                                      of every task, which ELF it used
#
# In gdb: "bt" (backtrace), "info threads", "thread N", "frame N",
# "info locals", "p <variable>". Quit with "q".
set -euo pipefail
cd "$(dirname "$0")/.."
fw="$PWD"
source scripts/idf_env.sh

usage() { sed -n '2,15p' "$0" | sed 's/^# \{0,1\}//'; exit 2; }

cmd="pull"
case "${1:-}" in
    pull|show|gdb|erase) cmd="$1"; shift ;;
    -h|--help) usage ;;
esac

dump=""
if [[ "$cmd" == "show" || "$cmd" == "gdb" ]]; then
    [[ $# -ge 1 && "$1" != -* ]] || usage
    dump="$1"
    shift
    [[ -f "$dump" ]] || { echo "no such file: $dump" >&2; exit 1; }
    dump="$(cd "$(dirname "$dump")" && pwd)/$(basename "$dump")"
fi

port="${ESPPORT:-}"
elf=""
while getopts "p:e:" opt; do
    case "$opt" in
        p) port="$OPTARG" ;;
        e) elf="$OPTARG" ;;
        *) usage ;;
    esac
done

port_args=()
[[ -z "$port" ]] || port_args=(--port "$port")

parttool=(python "$IDF_PATH/components/partition_table/parttool.py"
          ${port_args[@]+"${port_args[@]}"} --partition-table-offset 0x10000)

# Pick the ELF whose hash is in the dump
pick_elf() {
    if [[ -n "$elf" ]]; then
        [[ -f "$elf" ]] || { echo "no such ELF: $elf" >&2; exit 1; }
        return
    fi
    local cands=()
    [[ -f "$fw/xiao/build/munink.elf" ]] && cands+=("$fw/xiao/build/munink.elf")
    for f in "$fw"/elf/*.elf; do
        [[ -f "$f" ]] && cands+=("$f")
    done
    if [[ ${#cands[@]} -eq 0 ]] ||
       ! elf="$(python "$fw/scripts/find_elf.py" --dump "$dump" "${cands[@]}")"; then
        echo "No ELF matches this dump. It came from a build that isn't in" >&2
        echo "xiao/build/ or firmware/elf/. Pass the right one with -e." >&2
        exit 1
    fi
}

decode() {
    echo "elf: ${elf#"$fw/"}"
    echo
    python -m esp_coredump --chip esp32c6 info_corefile \
        --core "$dump" --core-format raw "$elf"
}

case "$cmd" in
pull)
    mkdir -p "$fw/crash"
    dump="$fw/crash/$(date +%Y%m%d-%H%M%S).bin"
    echo "reading the coredump partition..."
    if ! out="$("${parttool[@]}" read_partition --partition-name coredump \
                --output "$dump" 2>&1)"; then
        echo "$out" >&2
        echo "Couldn't read the unit. Is the serial monitor still open?" >&2
        exit 1
    fi
    # An erased partition reads as all 0xFF
    if python -c "import sys; d=open(sys.argv[1],'rb').read(64); sys.exit(0 if d==b'\xff'*len(d) else 1)" "$dump"; then
        echo "no core dump on the unit"
        rm -f "$dump"
        exit 0
    fi
    pick_elf
    report="${dump%.bin}.txt"
    decode | tee "$report"
    echo
    echo "saved: ${dump#"$fw/"} and ${report#"$fw/"}"
    echo "clear it on the unit: ./scripts/coredump.sh erase (or 'flash coredump erase')"
    ;;
show)
    pick_elf
    decode
    ;;
gdb)
    pick_elf
    python -m esp_coredump --chip esp32c6 dbg_corefile \
        --core "$dump" --core-format raw "$elf"
    ;;
erase)
    "${parttool[@]}" erase_partition --partition-name coredump
    echo "erased"
    ;;
esac
