#!/usr/bin/env bash
# Sourced by the xiao scripts: make sure idf.py is on PATH.
# If it isn't, sources the EIM activation script. Override the path with
# IDF_ACTIVATE=/path/to/activate_idf_vX.Y.Z.sh if yours lives elsewhere.

if ! command -v idf.py >/dev/null; then
    IDF_ACTIVATE="${IDF_ACTIVATE:-$(ls "$HOME"/.espressif/tools/activate_idf_v*.sh 2>/dev/null | tail -n 1)}"
    if [[ -z "$IDF_ACTIVATE" || ! -f "$IDF_ACTIVATE" ]]; then
        echo "idf.py not on PATH and no EIM activation script found." >&2
        echo "Find it with: find ~/.espressif -name 'activate_idf_*'" >&2
        echo "then: export IDF_ACTIVATE=<that path>" >&2
        exit 1
    fi
    # The activation script reads variables that may be unset
    # (ZSH_VERSION under bash), so relax -u while sourcing it
    set +u
    # shellcheck disable=SC1090
    source "$IDF_ACTIVATE" >/dev/null
    set -u
fi
