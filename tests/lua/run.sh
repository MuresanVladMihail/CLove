#!/bin/sh
# Smoke test for the Lua backend: build CLove with -DUSE_LUA=ON, then
#   tests/lua/run.sh path/to/clove
# It runs tests/lua/main.lua for a few frames and passes when it prints
# CLOVE_TEST_OK and exits with 0. SDL's dummy audio driver keeps it silent.
set -u
here=$(cd "$(dirname "$0")" && pwd)
clove=${1:?usage: tests/lua/run.sh path/to/clove}
clove=$(cd "$(dirname "$clove")" && pwd)/$(basename "$clove")
scratch=$(mktemp -d "${TMPDIR:-/tmp}/clove_lua.XXXXXX")
trap 'rm -rf "$scratch"' EXIT
cp "$here/main.lua" "$scratch/main.lua"
cp "$here/../fh/assets/sheet.png" "$scratch/"
[ -n "${SDL_AUDIO_DRIVER:-}${SDL_AUDIODRIVER:-}" ] || export SDL_AUDIO_DRIVER=dummy
status=0
(cd "$scratch" && "$clove") > "$scratch/out.log" 2>&1 || status=$?
cat "$scratch/out.log"
if [ "$status" -eq 0 ] && grep -q '^CLOVE_TEST_OK$' "$scratch/out.log"; then
    echo "lua smoke test: ok"
else
    echo "lua smoke test: FAILED (exit $status)"
    exit 1
fi
