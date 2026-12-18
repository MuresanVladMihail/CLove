#!/bin/sh
# Hidden mode (CLOVE_HIDDEN=1) end to end. tools/check.sh runs it on both builds.
#
#   tests/hidden/run.sh path/to/clove
#
# 1. main.fh draws a known frame, a frame after love.window.setMode() and the
#    error screen, all hidden, photographed by CLOVE_SCREENSHOT and
#    CLOVE_ERROR_SCREENSHOT; its verify phase checks the pixels and sizes. A
#    hidden error with no screenshot asked for must end the run, not wait for
#    a key nobody can press.
# 2. On macOS, no_window.swift watches a hidden run that calls everything that
#    could show the window and fails if one of clove's windows is ever on
#    screen, if clove gets a Dock icon or if it becomes the active app.
# 3. With CLOVE_CHECK_VISIBLE=1, and always in CI, the scene is drawn once more
#    in a window on screen, and the hidden and visible pictures must be the
#    same, but for the samples along a smoothed edge (compare_shots() in main.fh
#    says why); on macOS the window check is shown to see that window. These
#    are the only windows this script opens.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
bin=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
out=$(mktemp -d "${TMPDIR:-/tmp}/clove-hidden.XXXXXX")
trap 'rm -rf "$out"' EXIT
cd "$here"

export SDL_AUDIO_DRIVER="${SDL_AUDIO_DRIVER:-dummy}"
unset CLOVE_SCREENSHOT CLOVE_SCREENSHOT_FRAME CLOVE_ERROR_SCREENSHOT CLOVE_NO_ERROR_SCREEN
unset CLOVE_TEST_INPUT HIDDEN_PHASE

# A run that hangs -- an error screen waiting for a key -- is killed after a
# minute and fails, instead of holding up the whole check.
bounded() {
    "$@" &
    pid=$!
    (sleep 60 && kill "$pid" 2>/dev/null) &
    dog=$!
    status=0
    wait "$pid" || status=$?
    { kill "$dog" && wait "$dog"; } 2>/dev/null || true
    return "$status"
}

# phase [VAR=value ...]: one hidden run of main.fh, its output in $out/<phase>.log
hidden() {
    phase=$1
    shift
    bounded env CLOVE_HIDDEN=1 HIDDEN_PHASE="$phase" "$@" "$bin" > "$out/$phase.log" 2>&1
}

fail() {
    echo "tests/hidden: $1" >&2
    [ -f "$out/$2.log" ] && sed 's/^/    /' "$out/$2.log" >&2
    exit 1
}

hidden scene CLOVE_SCREENSHOT="$out/scene.png" CLOVE_SCREENSHOT_FRAME=5 || fail "scene failed" scene
hidden resize CLOVE_SCREENSHOT="$out/resize.png" CLOVE_SCREENSHOT_FRAME=5 || fail "resize failed" resize
if hidden error CLOVE_ERROR_SCREENSHOT="$out/error.png"; then
    fail "a script error must end the run with a failure" error
fi
[ -s "$out/error.png" ] || fail "no picture of the error screen" error
if hidden error; then
    fail "a script error must end the run with a failure" error
fi
[ "$status" -lt 128 ] || fail "a hidden error screen must not wait for a key (exit $status)" error
# The window's multisampling, as the engine reports it for a hidden run.
samples=$(sed -n 's/^Hidden window (CLOVE_HIDDEN): frames drawn offscreen, \([0-9]*\) samples.*/\1/p' \
    "$out/scene.log")
[ -n "$samples" ] || fail "the engine did not say the run was hidden" scene
hidden verify HIDDEN_OUT="$out" HIDDEN_SAMPLES="$samples" || fail "the pictures are wrong" verify
grep -q CLOVE_TEST_OK "$out/verify.log" || fail "verify did not finish" verify
echo "Hidden frames ($samples samples), resize and error screen: pixels and sizes as drawn"

if [ "$(uname -s)" = Darwin ]; then
    xcrun swiftc -O -o "$out/no_window" no_window.swift
    bounded "$out/no_window" "$bin" "$here" > "$out/linger.log" 2>&1 ||
        fail "a hidden run showed itself" linger
    grep -q HIDDEN_LINGER_OK "$out/linger.log" || fail "linger did not finish" linger
    grep '^no_window' "$out/linger.log"
else
    hidden linger || fail "linger failed" linger
    grep -q HIDDEN_LINGER_OK "$out/linger.log" || fail "linger did not finish" linger
fi

if [ "${CLOVE_CHECK_VISIBLE:-0}" = 1 ] || [ "${GITHUB_ACTIONS:-}" = true ]; then
    bounded env CLOVE_HIDDEN=0 HIDDEN_PHASE=scene CLOVE_SCREENSHOT="$out/visible.png" \
        CLOVE_SCREENSHOT_FRAME=5 "$bin" > "$out/visible.log" 2>&1 || fail "visible scene failed" visible
    if cmp -s "$out/scene.png" "$out/visible.png"; then
        echo "The hidden frame is the visible one, byte for byte"
    else
        # See compare_shots() in main.fh: only a multisampled edge may differ.
        hidden compare HIDDEN_OUT="$out" || fail "the hidden frame is not the frame on screen" compare
        edge=$(sed -n 's/^HIDDEN_COMPARE_OK \([0-9]*\).*/\1/p' "$out/compare.log")
        echo "The hidden frame is the visible one, but for $edge pixels of a smoothed edge"
    fi
    if [ "$(uname -s)" = Darwin ]; then
        bounded "$out/no_window" "$bin" "$here" visible > "$out/show.log" 2>&1 ||
            fail "the window check did not see a window on screen" show
        grep '^no_window' "$out/show.log"
    fi
fi
