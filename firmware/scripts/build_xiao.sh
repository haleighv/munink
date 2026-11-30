#!/usr/bin/env bash
# Build the XIAO ESP32C6 firmware.
set -euo pipefail
cd "$(dirname "$0")/.."
source scripts/idf_env.sh
cd xiao

idf.py build
