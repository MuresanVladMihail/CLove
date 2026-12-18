#!/bin/sh
# Use a dedicated test build so the injected input fixture stays out of packages.
# CLOVE_STRICT_PORTABILITY turns the warnings a platform mismatch shows up as
# (an undeclared function, a pointer handed to an int, ...) into errors in
# CLove's own sources; see CMakeLists.txt. CI runs this script on every OS.
set -eu
cd "$(dirname "$0")/.."
build="${CHECK_BUILD:-build/check}"
mode=ON
case "${1:-}" in
    --2d) mode=OFF ;;
    "") ;;
    *) echo "usage: tools/check.sh [--2d]" >&2; exit 2 ;;
esac
if [ "$mode" = ON ]; then
    sh tools/check_duel.sh
    mkdir -p "$build"
    cc -std=c17 -Isrc/3rdparty/box3d/include tests/aurelia/frustum.c -lm -o "$build/test_frustum"
    "$build/test_frustum"
    python3 -B tests/aurelia/test_gates.py
    python3 -B tools/check_game.py
    python3 -B tests/aurelia/test_art.py
    python3 -B tools/check_art.py
    python3 -B src/3rdparty/FH/tools/gen_editor_support.py --check
    python3 -B src/3rdparty/FH/tools/Sublime/test_fh_builtins.py
    if [ "${GITHUB_ACTIONS:-}" != true ]; then
        # The Actions workflow runs the interpreter in a parallel job.
        mkdir -p "$build/fh-sanitized"
        cp -R src/3rdparty/FH/src src/3rdparty/FH/tests src/3rdparty/FH/Makefile "$build/fh-sanitized/"
        make -C "$build/fh-sanitized" TARGETS=debug_san CC=clang -j "${JOBS:-4}" test-suite
    fi
fi
cmake -S . -B "$build" -DCMAKE_EXPORT_COMPILE_COMMANDS=ON -DCLOVE_3D="$mode" -DUSE_FH=ON -DUSE_LUA=OFF -DSTATIC_LIB=OFF \
  -DBUILD_SHARED_LIBS=OFF -DCMAKE_BUILD_TYPE=Release -DCLOVE_TEST_INPUT=ON \
  -DCLOVE_STRICT_PORTABILITY=ON
cmake --build "$build" --target clove -j "${JOBS:-4}"
if [ "$mode" = ON ]; then
    python3 -B tests/aurelia/test_native_gates.py "$build"
    python3 -B tools/check_native.py "$build"
fi
bin="$(cd "$build" && pwd)/clove"
export CLOVE_NO_ERROR_SCREEN=1 CLOVE_SCREENSHOT_FRAME=600 CLOVE_SCREENSHOT="$bin-timeout.png"
sh tests/run_tests.sh "$bin"
(cd tests/input && CLOVE_TEST_INPUT=buttons "$bin") > "$build/input.log"
grep CLOVE_TEST_OK "$build/input.log"
# Touch and the app lifecycle (iOS), driven by the same fixture. The plain
# suite above runs these tests with no events; here they get them.
for scenario in touch:test_touch_events lifecycle:test_lifecycle_background \
                terminate:test_lifecycle_terminate; do
    name=${scenario%%:*}
    dir="$build/input-$name"
    rm -rf "$dir" && mkdir -p "$dir"
    cp "tests/fh/${scenario#*:}.fh" "$dir/main.fh"
    (cd "$dir" && CLOVE_TEST_INPUT="$name" "$bin") > "$dir.log"
    grep CLOVE_TEST_OK "$dir.log"
done
(cd tests/audio_device && SDL_AUDIO_DRIVER=dummy CLOVE_TEST_INPUT=audio-format "$bin") > "$build/audio_device.log"
grep CLOVE_TEST_OK "$build/audio_device.log"
(cd tests/bench_api && "$bin")
if [ "$mode" = ON ]; then tests/run_3d.sh "$bin"; fi
