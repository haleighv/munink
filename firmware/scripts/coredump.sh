#!/usr/bin/env bash
# Read the core dump from a unit's flash and decode it: crashed task,
# registers, backtraces of every task.
#
# Usage: ./coredump.sh [port] [elf]
#   port  serial port (default: ESPPORT, else auto-detect)
#   elf   the ELF of the firmware that crashed (default: xiao/build/munink.elf).
#         For a unit running an older release, pass that release's ELF from
#         firmware/elf/ (build_xiao.sh keeps one per version). The wrong ELF
#         decodes to nonsense.
#
# Then clear it on the unit with "flash coredump erase".
set -euo pipefail
cd "$(dirname "$0")/.."
source scripts/idf_env.sh
cd xiao

port="${1:-${ESPPORT:-}}"
elf="${2:-build/munink.elf}"

port_args=()
[[ -z "$port" ]] || port_args=(--port "$port")

# Reads the coredump partition through the table at 0x10000
# (CONFIG_PARTITION_TABLE_OFFSET), so it finds the partition on its own
python -m esp_coredump --chip esp32c6 ${port_args[@]+"${port_args[@]}"} \
    info_corefile --parttable-off 0x10000 "$elf"
