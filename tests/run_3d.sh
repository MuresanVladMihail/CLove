#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
bin=$(cd "$(dirname "$1")" && pwd)/clove
out=$(mktemp -d "${TMPDIR:-/tmp}/clove-3d.XXXXXX")
trap 'rm -rf "$out"' EXIT
# Hidden unless the caller says CLOVE_HIDDEN=0; see tools/check.sh.
export CLOVE_HIDDEN="${CLOVE_HIDDEN:-1}"
export CLOVE_NO_ERROR_SCREEN=1 CLOVE_SCREENSHOT_FRAME=4
export CLOVE_SCREENSHOT="$out/timeout.png"
python3 -B tests/check_api.py "$bin"
python3 -B tests/check_guide.py "$bin"
python3 -B tests/aurelia/check_scene.py "$bin"
python3 -B tests/aurelia/check_sculta.py "$bin"
python3 -B tests/aurelia/check_shift.py "$bin"
python3 -B tests/aurelia/check_tuning.py "$bin"
python3 -B tests/aurelia/check_editor.py "$bin"
python3 -B tests/aurelia/check_paths.py "$bin"
python3 -B tests/aurelia/check_title.py "$bin"
python3 -B tests/aurelia/check_arena.py "$bin" "$out/arena"
python3 -B art/coast/capture.py --binary "$bin" --output "$out/coast"
python3 -B art/coast/capture.py --storm --binary "$bin" --output "$out/storm"
cp tests/models/main.fh opt/examples/fh/aurelia/models/aurelia.glb opt/packages/orbit/examples/3d/harbor.glb "$out/"
(cd "$out" && "$bin") > "$out/model.log"
grep CLOVE_TEST_OK "$out/model.log"
# The 3D path, depth buffer and all, hidden and on screen: one frame of the
# models scene both ways. In CI, and here with CLOVE_CHECK_VISIBLE=1. Drawn in
# the window's own framebuffer on macOS or Linux, the two must be identical.
if [ "${CLOVE_CHECK_VISIBLE:-0}" = 1 ] || [ "${GITHUB_ACTIONS:-}" = true ]; then
    for hidden in 1 0; do
        (cd "$out" && CLOVE_HIDDEN=$hidden CLOVE_SCREENSHOT_FRAME=1 \
            CLOVE_SCREENSHOT="$out/model-$hidden.png" "$bin") > "$out/model-$hidden.log"
    done
    exact=
    if grep -q "^Hidden window (CLOVE_HIDDEN): frames drawn in the window's own" "$out/model-1.log"; then
        case "$(uname -s)" in Darwin | Linux) exact=--exact ;; esac
    fi
    python3 -B tests/hidden/compare.py $exact "$out/model-1.png" "$out/model-0.png"
fi
(cd opt/packages/orbit/tests && "$bin") > "$out/orbit.log"
grep CLOVE_TEST_OK "$out/orbit.log"
(cd opt/packages/orbit/examples/2d && CLOVE_SCREENSHOT="$out/sunskip.png" "$bin")
(cd opt/packages/orbit/examples/3d && ORBIT_TEST=1 CLOVE_SCREENSHOT="$out/harbor.png" "$bin") > "$out/harbor.log"
grep ORBIT_3D_OK "$out/harbor.log"
for demo in sunskip harbor; do test -s "$out/$demo.png"; done
python3 -B tests/aurelia/check_terrace.py "$bin" "$out/terrace"
root="$PWD"
cd opt/examples/fh/aurelia
for state in all drive inside complete pause; do
    AURELIA_TEST="$state" CLOVE_SCREENSHOT="$out/$state.png" "$bin" > "$out/$state.log"
    test -s "$out/$state.png"
done
grep 'restart and 600 steps' "$out/all.log"
python3 -B "$root/tests/aurelia/compare.py" "$bin" "$out"
CLOVE_TEST_INPUT=reload CLOVE_SCREENSHOT="$out/reload.png" "$bin" > "$out/reload.log"
grep "Tuning reloaded" "$out/reload.log"
CLOVE_TEST_INPUT=editor CLOVE_SCREENSHOT="$out/editor.png" "$bin" > "$out/editor.log"
grep "AURELIA_EDITOR_OPEN" "$out/editor.log"
test -s "$out/editor.png"
# The test build delivers Escape through the SDL queue. If the callback ignores
# it, screenshot_tick produces the sentinel on frame four and fails the test.
CLOVE_TEST_INPUT=escape CLOVE_SCREENSHOT="$out/active.png" "$bin"
test ! -e "$out/active.png"
AURELIA_TEST=pause CLOVE_TEST_INPUT=escape CLOVE_SCREENSHOT="$out/paused.png" "$bin"
test ! -e "$out/paused.png"
echo "Orbit, models, Aurelia and Escape checks passed"
