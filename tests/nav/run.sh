#!/bin/sh
# Builds the A* core (src/nav/nav.c) with its standalone test under
# AddressSanitizer and UndefinedBehaviorSanitizer, and runs it. No engine, no
# FH: the core is plain C99 and is tested as such.
#
#   sh tests/nav/run.sh              # cc
#   CC=clang sh tests/nav/run.sh
#
# CI runs it with gcc-14 and clang (.github/workflows/check.yml, job "nav").
set -eu
cd "$(dirname "$0")/../.."
cc=${CC:-cc}
out=${NAV_TEST_BIN:-build/nav_test}
mkdir -p "$(dirname "$out")"
# -fno-sanitize-recover makes the first finding fatal, so a UBSan report fails
# the run instead of scrolling past.
$cc -std=c99 -Wall -Wextra -Wvla -Werror -g -O1 -fno-omit-frame-pointer \
    -fsanitize=address,undefined -fno-sanitize-recover=all \
    src/nav/nav.c tests/nav/test_nav.c -lm -o "$out"
# LeakSanitizer is part of ASan on Linux; Apple's toolchain refuses the option.
leaks=1
[ "$(uname -s)" = Linux ] || leaks=0
ASAN_OPTIONS=detect_leaks=$leaks:abort_on_error=1 "$out"
