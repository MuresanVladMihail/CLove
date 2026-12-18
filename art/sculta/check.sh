#!/bin/sh
# Regeneration check. The desktop suite also tests the committed GLB offline.
set -eu
cd "$(dirname "$0")"
out=$(mktemp -d "${TMPDIR:-/tmp}/sculta.XXXXXX")
trap 'rm -rf "$out"' EXIT
npx -y --ignore-scripts sculta-3d@0.4.7 eval --strict --out "$out/flange.glb" \
    --render "$out/flange.png" --draw "$out/flange.svg" < flange.sculta
for suffix in glb png svg; do
    cmp "flange.$suffix" "$out/flange.$suffix"
done
