#!/bin/sh
# One failing callback stops the game with its own message, reported once,
# and no callback runs after it (src/fhapi/callback.c).
#
#   tests/callback_error/run.sh path/to/clove     (a -DCLOVE_TEST_INPUT=ON build)
#
# main.fh fails in every input callback, lifecycle.fh in love_focus,
# love_visible and love_lowmemory, quit.fh in love_quit (asked by the
# window's close button), config_fails.fh in love_config. Each
# CLOVE_TEST_INPUT scenario below sends a burst of one kind of input, so that
# several callbacks are due at once; the first must be the only one that
# runs, and its error must be reported as FH made it: "ERROR: main.fh:<line>:
# <col>: error: boom from <callback>", with one traceback. The input callbacks used to set the error again
# from its own rendered text, which formatted a buffer onto itself and gave
# "error: main.fh:...: error: boom" with the traceback twice, and the events
# after it still ran the script, whose next failure replaced the message.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
bin=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
out=$(mktemp -d "${TMPDIR:-/tmp}/clove-callback-error.XXXXXX")
trap 'rm -rf "$out"' EXIT

export CLOVE_HIDDEN="${CLOVE_HIDDEN:-1}" SDL_AUDIO_DRIVER="${SDL_AUDIO_DRIVER:-dummy}"
export CLOVE_NO_ERROR_SCREEN=1
unset CLOVE_SCREENSHOT CLOVE_SCREENSHOT_FRAME CLOVE_TEST_INPUT

fails=0
# expect <scenario> <script> <callback> <file>: run the script as main.fh
# and check what it printed.
expect() {
    scenario=$1 script=$2 callback=$3 file=$4
    dir="$out/$scenario"
    mkdir -p "$dir"
    cp "$here/$script" "$dir/main.fh"
    if [ "$scenario" = config ]; then
        cp "$here/config_fails.fh" "$dir/config.fh"
    fi
    code=0
    if [ "$scenario" = config ]; then
        (cd "$dir" && "$bin") > "$dir.log" 2>&1 || code=$?
    else
        (cd "$dir" && CLOVE_TEST_INPUT="$scenario" "$bin") > "$dir.log" 2>&1 || code=$?
    fi
    problem=""
    ran=$(grep -c '^CALLBACK_RAN ' "$dir.log" || true)
    if [ "$code" -ne 1 ]; then
        problem="exit $code, not 1"
    elif [ "$ran" -ne 1 ]; then
        problem="$ran callbacks ran, not one"
    elif ! grep -Eq "^CALLBACK_RAN $callback( |\$)" "$dir.log"; then
        problem="the callback that ran is not $callback"
    elif [ "$(grep -c 'boom' "$dir.log")" -ne 1 ]; then
        problem="the message is not there once"
    elif ! grep -Eqx "ERROR: $file:[0-9]+:[0-9]+: error: boom from $callback" "$dir.log"; then
        problem="the error is not reported as FH made it"
    elif [ "$(grep -c 'Traceback' "$dir.log")" -ne 1 ]; then
        problem="the traceback is not there once"
    fi
    if [ -n "$problem" ]; then
        fails=$((fails + 1))
        echo "  FAIL  $scenario: $problem"
        sed 's/^/        /' "$dir.log"
    else
        echo "  PASS  $scenario: $callback"
    fi
}

expect buttons main.fh love_mousepressed main.fh
expect escape main.fh love_keypressed main.fh
expect touch main.fh love_touchpressed main.fh
expect gamepad main.fh love_joystickpressed main.fh
expect lifecycle lifecycle.fh love_focus main.fh
expect quit quit.fh love_quit main.fh
expect config main.fh love_config config.fh
[ "$fails" -eq 0 ] && echo "CALLBACK_ERROR_OK"
exit "$fails"
