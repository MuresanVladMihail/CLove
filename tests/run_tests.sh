#!/bin/sh
# CLove FH test runner.
#
# Each tests/fh/test_*.fh is a self-contained CLove program: its love_load()
# runs assertions (failing via FH's error()), prints CLOVE_TEST_OK and quits.
# tests/fh/assets/ is copied next to it, for tests that load real files.
# Each tests/fh/xfail_*.fh is expected to fail (exit non-zero, and below 128 --
# a signal means it crashed rather than raised) — these lock in the
# argument-validation guards in the bindings.
#
# CLove always loads "main.fh" from the current directory, so every test is
# copied into a scratch dir as main.fh and run from there. Pass/fail is taken
# from the process exit code (0 = ok) and, for positive tests, the presence of
# the CLOVE_TEST_OK marker.
#
# CLOVE_TEST_SKIP="test_a test_b" leaves the named tests out; each is listed
# as SKIP and counted apart. It is for a failure that is understood, tracked
# and specific to one platform -- whoever sets it says why, next to it. A name
# that matches no test is an error, so a renamed test cannot drop out of the
# skip list and back into silence.
#
# Usage: tests/run_tests.sh [path-to-clove-binary]
set -u

here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/.." && pwd)

clove=${1:-}
if [ -z "$clove" ]; then
    for c in "$root/build/clove" "$root/build/install/usr/local/bin/clove" "$root/clove"; do
        [ -x "$c" ] && clove="$c" && break
    done
fi
if [ -z "$clove" ] || [ ! -x "$clove" ]; then
    echo "error: clove binary not found. Build it first (./build_osx.sh or"
    echo "       ./build_linux.sh) or pass its path: tests/run_tests.sh path/to/clove"
    exit 2
fi

# Every test opens a window, hidden unless the caller says CLOVE_HIDDEN=0:
# nothing appears on screen or takes the focus (see graphics_setHidden() in
# src/graphics/graphics.c). SDL's dummy video driver
# has no GL at all, so CLOVE_HEADLESS=1 forcing it is for the non-GL tests only.
export CLOVE_HIDDEN="${CLOVE_HIDDEN:-1}"
[ "${CLOVE_HEADLESS:-0}" = "1" ] && export SDL_VIDEODRIVER=dummy

# The audio tests play at full volume and measure the mix. SDL's dummy driver
# mixes all the same, in silence; name another driver to override it.
if [ -z "${SDL_AUDIO_DRIVER:-}" ] && [ -z "${SDL_AUDIODRIVER:-}" ]; then
    export SDL_AUDIO_DRIVER=dummy
fi

# A failing script normally gets the pink error screen, which waits for a
# keypress. Every xfail_* test would hang on it, so switch it off here; the
# exit code the runner reads is the same either way.
export CLOVE_NO_ERROR_SCREEN=1

scratch=$(mktemp -d "${TMPDIR:-/tmp}/clove_tests.XXXXXX")
trap 'rm -rf "$scratch"' EXIT

pass=0
fail=0
skip=0
failed_list=""
skip_list=${CLOVE_TEST_SKIP:-}

for s in $skip_list; do
    if [ ! -e "$here/fh/$s.fh" ]; then
        echo "error: CLOVE_TEST_SKIP names $s, but there is no tests/fh/$s.fh"
        exit 2
    fi
done

run_one() {
    test_file=$1
    name=$(basename "$test_file" .fh)
    expect_fail=0
    case "$name" in xfail_*) expect_fail=1 ;; esac

    case " $skip_list " in
        *" $name "*)
            skip=$((skip + 1))
            printf '  SKIP  %s (CLOVE_TEST_SKIP)\n' "$name"
            return ;;
    esac

    rm -f "$scratch/main.fh" "$scratch/config.fh"
    cp "$test_file" "$scratch/main.fh"
    # A test that needs a config.fh has one in fh/configs/, under its own name.
    if [ -f "$here/fh/configs/$name.fh" ]; then
        cp "$here/fh/configs/$name.fh" "$scratch/config.fh"
    fi

    # Tests that need real files on disk (e.g. an .svg to load) reach for them
    # under assets/, so that directory travels with them into the scratch dir.
    if [ -d "$here/fh/assets" ]; then
        rm -rf "$scratch/assets"
        cp -R "$here/fh/assets" "$scratch/assets"
    fi

    # Reusable FH packages travel too, so a test can `include "packages/<x>.fh"`
    # and exercise the real file rather than a copy that can drift.
    # Copied with their directories intact, not flattened: FH resolves an
    # include relative to the including file, so a package that includes its
    # own modules only works if it keeps its shape. A test then includes it by
    # the same path a game would.
    if [ -d "$root/opt/packages" ]; then
        rm -rf "$scratch/packages"
        cp -R "$root/opt/packages" "$scratch/packages"
    fi

    out=$( cd "$scratch" && "$clove" 2>&1 )
    code=$?

    ok=0
    if [ "$expect_fail" -eq 1 ]; then
        # Must fail, must not have reached the success marker -- and must fail
        # *cleanly*. A shell reports a killed process as 128+signal, so 134
        # (SIGABRT) or 139 (SIGSEGV) means the guard under test crashed instead
        # of raising a script error, which is the very thing these tests exist
        # to rule out.
        if [ "$code" -ne 0 ] && [ "$code" -lt 128 ] &&
           ! printf '%s' "$out" | grep -q CLOVE_TEST_OK; then
            ok=1
        fi
    else
        if [ "$code" -eq 0 ] && printf '%s' "$out" | grep -q CLOVE_TEST_OK; then
            ok=1
        fi
    fi

    if [ "$ok" -eq 1 ]; then
        pass=$((pass + 1))
        printf '  PASS  %s\n' "$name"
    else
        fail=$((fail + 1))
        failed_list="$failed_list $name"
        printf '  FAIL  %s (exit %d)\n' "$name" "$code"
        printf '%s\n' "$out" | grep -iE 'error|expected|should' | sed 's/^/        /'
    fi
}

echo "Running CLove FH tests with: $clove"
echo

for t in "$here"/fh/test_*.fh; do
    [ -e "$t" ] && run_one "$t"
done
for t in "$here"/fh/xfail_*.fh; do
    [ -e "$t" ] && run_one "$t"
done

echo
echo "------------------------------------"
if [ "$skip" -ne 0 ]; then
    echo "passed: $pass   failed: $fail   skipped: $skip"
else
    echo "passed: $pass   failed: $fail"
fi
if [ "$fail" -ne 0 ]; then
    echo "failed:$failed_list"
    exit 1
fi
echo "all tests passed"
