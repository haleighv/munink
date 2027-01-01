#!/usr/bin/env bash
# Copy xiao/build/munink.elf to firmware/elf/ (gitignored). Run after every
# build that may end up on a unit: build_xiao.sh and flash.sh call it.
#
# Decoding a core dump needs the exact ELF of the firmware that crashed.
# The name ends in the first 8 hex digits of the ELF's SHA-256 (the start
# of what "flash coredump" prints as "app"), so a dirty build never
# overwrites the ELF of an earlier one. coredump.sh and addr2line.sh find
# the right file by hash, not by name.
set -euo pipefail
cd "$(dirname "$0")/.."

src="xiao/${BUILD_DIR:-build}/munink.elf"
[[ -f "$src" ]] || { echo "no $src (build first)" >&2; exit 1; }
ver=$(git describe --always --dirty 2>/dev/null || echo unknown)
sha=$(python3 -c "import hashlib,sys; print(hashlib.sha256(open(sys.argv[1],'rb').read()).hexdigest()[:8])" "$src")
mkdir -p elf
dst="elf/munink-${ver}-${sha}.elf"
[[ -f "$dst" ]] || cp "$src" "$dst"
echo "elf: firmware/$dst"
