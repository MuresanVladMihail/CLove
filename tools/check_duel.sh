#!/bin/sh
# Use the same FH runtime, decisions, balance and simulation as the interactive build.
set -eu
cd "$(dirname "$0")/.."
build="${CHECK_BUILD:-build/check}"
mkdir -p "$build"
fh=src/3rdparty/FH/src
libs=-lm
if [ "$(uname)" = Linux ]; then libs="$libs -ldl"; fi
clang -std=gnu17 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer \
    -fno-sanitize-recover=all -I"$fh" tests/aurelia/duel.c native/aurelia/*.c \
    "$fh"/*.c "$fh"/map/*.c "$fh"/vec/*.c "$fh"/regex/*.c "$fh"/crypto/*.c "$fh"/tar/*.c \
    "$fh"/net/*.c \
    $libs -o "$build/duel"
"$build/duel" > "$build/duels.csv"
echo "Duel regression suite passed. Report in $build/duels.csv"
