#!/bin/sh
# tests/store/run.sh <clove> -- love.store against the pretend store, once for
# each CLOVE_STORE mode, all at the same time: each run mostly waits.
set -u
bin=$1
cd "$(dirname "$0")" || exit 2
logs=$(mktemp -d)
trap 'rm -rf "$logs"' EXIT
# tools/check.sh ends a game at frame 600, which a hidden one reaches too soon.
unset CLOVE_SCREENSHOT CLOVE_SCREENSHOT_FRAME
modes="ok owned restore cancel pending refund fail offline"
for mode in $modes; do
    CLOVE_STORE=$mode CLOVE_HIDDEN=1 CLOVE_NO_ERROR_SCREEN=1 SDL_AUDIO_DRIVER=dummy \
        "$bin" > "$logs/$mode" 2>&1 &
done
wait
status=0
for mode in $modes; do
    if ! grep -q CLOVE_TEST_OK "$logs/$mode" || grep -qi '^error' "$logs/$mode"; then
        echo "store: $mode failed"
        cat "$logs/$mode"
        status=1
    fi
done
[ $status = 0 ] && echo STORE_TEST_OK
exit $status
