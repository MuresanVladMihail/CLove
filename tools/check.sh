#!/bin/sh
# Use a dedicated test build so the injected input fixture stays out of packages.
set -eu
cd "$(dirname "$0")/.."
build="${CHECK_BUILD:-build/check}"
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
cmake -S . -B "$build" -DCMAKE_EXPORT_COMPILE_COMMANDS=ON -DUSE_FH=ON -DUSE_LUA=OFF -DSTATIC_LIB=OFF \
  -DBUILD_SHARED_LIBS=OFF -DCMAKE_BUILD_TYPE=Release -DCLOVE_TEST_INPUT=ON -DCLOVE_3D=ON
cmake --build "$build" --target clove -j "${JOBS:-4}"
python3 -B tests/aurelia/test_native_gates.py "$build"
python3 -B tools/check_native.py "$build"
bin="$(cd "$build" && pwd)/clove"
export CLOVE_NO_ERROR_SCREEN=1 CLOVE_SCREENSHOT_FRAME=600 CLOVE_SCREENSHOT="$bin-timeout.png"
sh tests/run_tests.sh "$bin"
(cd tests/input && CLOVE_TEST_INPUT=buttons "$bin") > "$build/input.log"
grep CLOVE_TEST_OK "$build/input.log"
(cd tests/bench_api && "$bin")

tests/run_3d.sh "$bin"
