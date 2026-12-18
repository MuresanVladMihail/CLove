#!/bin/sh
# Regenerate only catalog-dependent assets. Optional --playtest exercises every pattern.
set -eu
cd "$(dirname "$0")/.."
"${PYTHON:-python3}" -B tools/build_levels.py "${SCULTA_CLI:-node_modules/sculta-3d/bin/sculta.mjs}"
if [ "${1:-}" = "--playtest" ]; then
    ./tests/run.sh catalog
fi
