#!/bin/sh
# Use a dedicated test build so the injected input fixture stays out of packages.
set -eu
cd "$(dirname "$0")/.."
build="${CHECK_BUILD:-build/check}"
cmake -S . -B "$build" -DUSE_FH=ON -DUSE_LUA=OFF -DSTATIC_LIB=OFF \
  -DBUILD_SHARED_LIBS=OFF -DCMAKE_BUILD_TYPE=Release -DCLOVE_TEST_INPUT=ON
cmake --build "$build" --target clove -j "${JOBS:-4}"
bin="$(cd "$build" && pwd)/clove"
export CLOVE_NO_ERROR_SCREEN=1 CLOVE_SCREENSHOT_FRAME=600 CLOVE_SCREENSHOT="$bin-timeout.png"
sh tests/run_tests.sh "$bin"
(cd tests/input && CLOVE_TEST_INPUT=buttons "$bin") > "$build/input.log"
grep CLOVE_TEST_OK "$build/input.log"
(cd tests/bench_api && "$bin")
