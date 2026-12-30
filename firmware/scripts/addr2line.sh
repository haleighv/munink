#!/usr/bin/env bash
# Turn code addresses into function, file and line.
#
# Usage:
#   ./addr2line.sh [-e elf] <address or text>...
#   <paste text> | ./addr2line.sh [-e elf]
#
# Takes any text: the output of "flash coredump" on the CLI, a panic
# backtrace from a log, or bare addresses. It picks out every address in
# code (flash 0x42xxxxxx, internal RAM 0x408xxxxx) and looks each one up.
#
# ELF: -e if given. Otherwise, if the text has the "app <hash>" line from
# "flash coredump", the matching ELF from xiao/build/ or firmware/elf/.
# Otherwise xiao/build/munink.elf (right only if the unit runs that build).
#
# Example: copy everything "flash coredump" printed, then on macOS:
#   pbpaste | ./scripts/addr2line.sh
set -euo pipefail
cd "$(dirname "$0")/.."
fw="$PWD"
source scripts/idf_env.sh

elf=""
if [[ "${1:-}" == "-e" ]]; then
    elf="$2"
    shift 2
fi

if [[ $# -gt 0 ]]; then
    text="$*"
else
    text="$(cat)"
fi

if [[ -z "$elf" ]]; then
    sha="$(grep -oE 'app +[0-9a-f]{8,64}' <<<"$text" | head -1 | awk '{print $2}' || true)"
    if [[ -n "$sha" ]]; then
        cands=()
        [[ -f "$fw/xiao/build/munink.elf" ]] && cands+=("$fw/xiao/build/munink.elf")
        for f in "$fw"/elf/*.elf; do
            [[ -f "$f" ]] && cands+=("$f")
        done
        if [[ ${#cands[@]} -eq 0 ]] ||
           ! elf="$(python "$fw/scripts/find_elf.py" --sha "$sha" "${cands[@]}")"; then
            echo "No ELF matches app $sha. Pass the right one with -e." >&2
            exit 1
        fi
    else
        elf="$fw/xiao/build/munink.elf"
    fi
fi
[[ -f "$elf" ]] || { echo "no such ELF: $elf" >&2; exit 1; }
echo "elf: ${elf#"$fw/"}"

addrs="$(grep -oE '0x(42[0-7]|408)[0-9a-fA-F]{5}' <<<"$text" || true)"
if [[ -z "$addrs" ]]; then
    echo "no code addresses found" >&2
    exit 1
fi
# shellcheck disable=SC2086
riscv32-esp-elf-addr2line -pfiaC -e "$elf" $addrs
