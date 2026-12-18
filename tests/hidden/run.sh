#!/bin/sh
# Hidden mode (CLOVE_HIDDEN=1) end to end. tools/check.sh runs it on both builds.
#
#   tests/hidden/run.sh path/to/clove
#
# 1. main.fh draws a known frame, a frame that makes a canvas half-way and a
#    frame after love.window.setMode() to a bigger size, each hidden twice: on
#    the screen the engine picks (the window's own framebuffer, where it keeps
#    what is drawn) and offscreen (CLOVE_HIDDEN=offscreen). Then the error
#    screen. CLOVE_SCREENSHOT and CLOVE_ERROR_SCREENSHOT photograph them, and
#    the verify phase checks the pixels and sizes; the two pictures of the scene
#    may differ only on a smoothed edge (compare_shots() in main.fh says why).
#    On macOS, and on Linux in CI, the engine must pick the window's own
#    framebuffer. A hidden script error with no screenshot asked for must end
#    the run at once with exit 1, not wait for a key nobody can press.
# 2. A hidden run that calls everything that could show the window is watched
#    from outside: on macOS no_window.swift fails if one of clove's windows is
#    ever on screen, if clove gets a Dock icon, becomes the active app or keeps
#    the display awake; on Linux no_window_x11.py fails if one is ever mapped.
#    On macOS a copy started from inside a .app bundle must say that it gets a
#    Dock icon there (the copy's Info.plist says LSUIElement, so it does not).
# 3. With CLOVE_CHECK_VISIBLE=1, and always in CI, the scene is drawn once more
#    in a window on screen. On macOS and Linux a hidden picture drawn in the
#    window's own framebuffer must be that picture byte for byte; one drawn
#    offscreen, or elsewhere, may differ on a smoothed edge. On macOS the window check is shown to see that
#    window. These are the only windows this script opens.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
bin=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
out=$(mktemp -d "${TMPDIR:-/tmp}/clove-hidden.XXXXXX")
trap 'rm -rf "$out"' EXIT
cd "$here"

export SDL_AUDIO_DRIVER="${SDL_AUDIO_DRIVER:-dummy}"
unset CLOVE_SCREENSHOT CLOVE_SCREENSHOT_FRAME CLOVE_ERROR_SCREENSHOT CLOVE_NO_ERROR_SCREEN
unset CLOVE_TEST_INPUT HIDDEN_PHASE
own="in the window's own framebuffer"

# bounded seconds command...: a run that hangs -- an error screen waiting for a
# key -- is killed after that long and fails with 124, instead of holding up
# the whole check. With SIGKILL, its children first (no_window's clove): SDL
# turns SIGTERM into a quit event, which a waiting error screen takes as the
# key it waits for, and the run would look as if it had ended by itself.
bounded() {
    limit=$1
    shift
    rm -f "$out/timed-out"
    "$@" &
    pid=$!
    (sleep "$limit" && touch "$out/timed-out" && pkill -KILL -P "$pid"; kill -KILL "$pid") 2>/dev/null &
    dog=$!
    status=0
    wait "$pid" || status=$?
    { kill "$dog" && wait "$dog"; } 2>/dev/null || true
    [ ! -e "$out/timed-out" ] || status=124
    return "$status"
}

# hidden seconds name phase [VAR=value ...]: one hidden run of main.fh's phase,
# its output in $out/<name>.log. A later CLOVE_HIDDEN=... wins over the first.
hidden() {
    seconds=$1
    name=$2
    phase=$3
    shift 3
    bounded "$seconds" env CLOVE_HIDDEN=1 HIDDEN_PHASE="$phase" "$@" "$bin" > "$out/$name.log" 2>&1
}

fail() {
    echo "tests/hidden: $1" >&2
    [ -f "$out/$2.log" ] && sed 's/^/    /' "$out/$2.log" >&2
    exit 1
}

# Where a hidden run drew its frames, as the engine logged it.
screen_of() {
    sed -n 's/^Hidden window (CLOVE_HIDDEN): frames drawn \(.*\), [0-9]* samples$/\1/p' "$out/$1.log"
}

# compare a b: two pictures of the scene that are not the same file; $edge is
# how many pixels of a smoothed edge differ.
# cmp is not everywhere (MSYS2 on the Windows runner has no diffutils);
# cksum is in coreutils.
same_file() {
    [ "$(cksum < "$1")" = "$(cksum < "$2")" ]
}

compare() {
    hidden 60 compare compare HIDDEN_OUT="$out" HIDDEN_A="$1" HIDDEN_B="$2" ${3:+"$3"} ||
        fail "$1 and $2 are not the same scene" compare
    edge=$(sed -n 's/^HIDDEN_COMPARE_OK \([0-9]*\).*/\1/p' "$out/compare.log")
}

for value in 1 offscreen; do
    suffix=
    [ "$value" = 1 ] || suffix=-offscreen
    for phase in scene lazy resize; do
        hidden 60 "$phase$suffix" "$phase" CLOVE_HIDDEN="$value" CLOVE_SCREENSHOT="$out/$phase$suffix.png" \
            CLOVE_SCREENSHOT_FRAME=5 || fail "$phase$suffix failed" "$phase$suffix"
    done
done
status=0
hidden 60 error-shot error CLOVE_ERROR_SCREENSHOT="$out/error.png" || status=$?
[ "$status" -eq 1 ] || fail "a script error must end the run with exit 1 (exit $status)" error-shot
[ -s "$out/error.png" ] || fail "no picture of the error screen" error-shot
status=0
hidden 10 error error || status=$?
[ "$status" -eq 1 ] || fail "a hidden script error must end the run with exit 1, not wait for a key (exit $status)" error

# The window's multisampling, as the engine reports it for a hidden run.
samples=$(sed -n 's/^Hidden window (CLOVE_HIDDEN): .*, \([0-9]*\) samples$/\1/p' "$out/scene.log")
[ -n "$samples" ] || fail "the engine did not say the run was hidden" scene
screen=$(screen_of scene)
[ "$(screen_of scene-offscreen)" = offscreen ] || fail "CLOVE_HIDDEN=offscreen did not draw offscreen" scene-offscreen
if [ "$(uname -s)" = Darwin ] || { [ "$(uname -s)" = Linux ] && [ "${GITHUB_ACTIONS:-}" = true ]; }; then
    [ "$screen" = "$own" ] || fail "the window's own framebuffer should keep what is drawn here" scene
fi
hidden 60 verify verify HIDDEN_OUT="$out" HIDDEN_SAMPLES="$samples" || fail "the pictures are wrong" verify
grep -q CLOVE_TEST_OK "$out/verify.log" || fail "verify did not finish" verify
apart="byte for byte"
if ! same_file "$out/scene.png" "$out/scene-offscreen.png"; then
    compare scene.png scene-offscreen.png
    apart="but for $edge pixels of a smoothed edge"
fi
echo "Hidden frames ($samples samples, drawn $screen), resize and error screen: pixels and sizes as drawn;" \
    "offscreen the same $apart"

if [ "$(uname -s)" = Darwin ]; then
    xcrun swiftc -O -o "$out/no_window" no_window.swift
    bounded 60 "$out/no_window" "$bin" "$here" > "$out/linger.log" 2>&1 || fail "a hidden run showed itself" linger
    grep -q HIDDEN_LINGER_OK "$out/linger.log" || fail "linger did not finish" linger
    grep '^no_window' "$out/linger.log"
    # Info.plist makes a bundled process a regular app before SDL starts. This
    # one says LSUIElement, so that the check itself puts no icon in the Dock.
    app="$out/Probe.app/Contents"
    mkdir -p "$app/MacOS" "$app/Resources"
    cp "$bin" "$app/MacOS/clove"
    cp main.fh "$app/Resources/"
    printf '%s\n' '<?xml version="1.0" encoding="UTF-8"?>' '<plist version="1.0"><dict>' \
        '<key>CFBundleExecutable</key><string>clove</string>' \
        '<key>CFBundleIdentifier</key><string>org.clove.hidden-probe</string>' \
        '<key>CFBundlePackageType</key><string>APPL</string>' \
        '<key>LSUIElement</key><true/></dict></plist>' > "$app/Info.plist"
    bounded 60 env CLOVE_HIDDEN=1 HIDDEN_PHASE=scene CLOVE_SCREENSHOT="$out/bundle.png" CLOVE_SCREENSHOT_FRAME=2 \
        "$app/MacOS/clove" > "$out/bundle.log" 2>&1 || fail "the bundled run failed" bundle
    grep -q 'inside a .app bundle' "$out/bundle.log" || fail "a bundled hidden run must say it gets a Dock icon" bundle
elif [ "$(uname -s)" = Linux ] && command -v python3 > /dev/null; then
    bounded 60 python3 -B no_window_x11.py "$bin" "$here" > "$out/linger.log" 2>&1 ||
        fail "a hidden run mapped a window" linger
    grep -q HIDDEN_LINGER_OK "$out/linger.log" || fail "linger did not finish" linger
    grep '^no_window_x11' "$out/linger.log"
else
    if [ "$(uname -s)" = Linux ] && [ "${GITHUB_ACTIONS:-}" = true ]; then
        fail "CI must watch the hidden window from outside, with python3" scene
    fi
    hidden 60 linger linger || fail "linger failed" linger
    grep -q HIDDEN_LINGER_OK "$out/linger.log" || fail "linger did not finish" linger
fi

if [ "${CLOVE_CHECK_VISIBLE:-0}" = 1 ] || [ "${GITHUB_ACTIONS:-}" = true ]; then
    bounded 60 env CLOVE_HIDDEN=0 HIDDEN_PHASE=scene CLOVE_SCREENSHOT="$out/visible.png" \
        CLOVE_SCREENSHOT_FRAME=5 "$bin" > "$out/visible.log" 2>&1 || fail "visible scene failed" visible
    if same_file "$out/scene.png" "$out/visible.png"; then
        echo "The hidden frame is the visible one, byte for byte"
    elif [ "$screen" = "$own" ] && { [ "$(uname -s)" = Darwin ] || [ "$(uname -s)" = Linux ]; }; then
        fail "drawn in the window's own framebuffer, the hidden frame must be the visible one" scene
    else
        # WGL with Mesa's llvmpipe (the Windows runner) reports the visible
        # window's samples but never resolves them, so its edges are hard
        # while the hidden frame, drawn offscreen with a resolve, is smoothed.
        unresolved=
        case "$(uname -s)" in MINGW* | MSYS* | CYGWIN*) unresolved=HIDDEN_B_UNRESOLVED=1 ;; esac
        compare scene.png visible.png "$unresolved"
        echo "The hidden frame is the visible one, but for $edge pixels of a smoothed edge"
    fi
    if [ "$(uname -s)" = Darwin ]; then
        bounded 60 "$out/no_window" "$bin" "$here" visible > "$out/show.log" 2>&1 ||
            fail "the window check did not see a window on screen" show
        grep '^no_window' "$out/show.log"
    fi
fi
