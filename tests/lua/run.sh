#!/bin/sh
# Smoke test for the Lua backend: build CLove with -DUSE_LUA=ON, then
#   tests/lua/run.sh path/to/clove
# It runs tests/lua/main.lua for a few frames and passes when it prints
# CLOVE_TEST_OK and exits with 0. SDL's dummy audio driver keeps it silent, and
# it runs hidden (CLOVE_HIDDEN=1) unless CLOVE_HIDDEN=0 says otherwise. On Linux
# it also runs tests/lua/hidden, a game that makes its window with setMode(),
# hidden, and tests/hidden/no_window_x11.py fails if that window is ever mapped.
set -u
here=$(cd "$(dirname "$0")" && pwd)
clove=${1:?usage: tests/lua/run.sh path/to/clove}
clove=$(cd "$(dirname "$clove")" && pwd)/$(basename "$clove")
scratch=$(mktemp -d "${TMPDIR:-/tmp}/clove_lua.XXXXXX")
trap 'rm -rf "$scratch"' EXIT
cp "$here/main.lua" "$scratch/main.lua"
cp "$here/../fh/assets/sheet.png" "$scratch/"
[ -n "${SDL_AUDIO_DRIVER:-}${SDL_AUDIODRIVER:-}" ] || export SDL_AUDIO_DRIVER=dummy
export CLOVE_HIDDEN="${CLOVE_HIDDEN:-1}"
status=0
(cd "$scratch" && "$clove") > "$scratch/out.log" 2>&1 || status=$?
cat "$scratch/out.log"
if [ "$status" -eq 0 ] && grep -q '^CLOVE_TEST_OK$' "$scratch/out.log"; then
    echo "lua smoke test: ok"
else
    echo "lua smoke test: FAILED (exit $status)"
    exit 1
fi
if [ "$(uname -s)" = Linux ] && command -v python3 > /dev/null; then
    mkdir "$scratch/hidden"
    cp "$here/hidden/conf.lua" "$here/hidden/main.lua" "$scratch/hidden/"
    if python3 -B "$here/../hidden/no_window_x11.py" "$clove" "$scratch/hidden" > "$scratch/hidden.log" 2>&1 &&
        grep -q '^CLOVE_TEST_OK$' "$scratch/hidden.log"; then
        grep '^no_window_x11' "$scratch/hidden.log"
        echo "lua hidden window test: ok"
    else
        cat "$scratch/hidden.log"
        echo "lua hidden window test: FAILED"
        exit 1
    fi
fi
