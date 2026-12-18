#!/bin/sh
# Golden images: renders every scene in tests/golden/scenes with a real CLove
# and compares the frame with tests/golden/expected. tests/golden/README.md
# says what each scene covers and when to re-record.
#
#   tests/golden/run_golden.sh [--3d] [--update] [--clove PATH] [--only NAME]
#                              [--tolerance CHANNEL[:PERCENT]] [--frame N] [--out DIR]
#
#   --3d          also the 3d_* scenes; builds with -DCLOVE_3D=ON (a --clove
#                 binary must have been built that way)
#   --update      record: copy what was rendered to expected/ instead of
#                 comparing (and expected/RENDERER.txt, the GL that drew it)
#   --clove PATH  a Linux clove to use instead of building one
#   --only NAME   one scene (its file name without .fh)
#   --tolerance   0:0 by default, bit-exact. CHANNEL is how far apart a
#                 channel may be, PERCENT how many pixels may be further
#                 (for a later Metal mode; see docs/GRAPHICS_BACKEND.md)
#   --frame N     which frame to photograph (default 4, or $GOLDEN_FRAME)
#   --out DIR     where the pictures, logs and diffs go (default
#                 build/golden/out)
#
# Exit status: 0 every scene matched; 1 a scene failed; 2 a usage or setup
# error; 3 a scene differed and the pictures were drawn by another renderer
# than the one that recorded them (expected/RENDERER.txt: a Mesa update), so
# the difference may be Mesa's rather than CLove's.
#
# Everything runs on Linux, under Xvfb, with Mesa's llvmpipe: the expected
# pictures are what that draws, bit for bit. Anywhere else (macOS, or with
# GOLDEN_DOCKER=1) the script runs itself in Docker, in $GOLDEN_IMAGE
# (default clove-ci-u24:latest), so no window ever opens on the machine:
# the window is on Xvfb's screen inside the container. It never starts clove
# outside Linux.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)

usage() {
    sed -n '6,25p' "$0" | sed 's/^# \{0,1\}//'
}

threed=0
update=0
clove=""
only=""
tolerance="0:0"
frame="${GOLDEN_FRAME:-4}"
out=""
while [ $# -gt 0 ]; do
    case "$1" in
        --3d) threed=1 ;;
        --update) update=1 ;;
        --clove) clove=$2; shift ;;
        --only) only=$2; shift ;;
        --tolerance) tolerance=$2; shift ;;
        --frame) frame=$2; shift ;;
        --out) out=$2; shift ;;
        -h|--help) usage; exit 0 ;;
        *) usage >&2; exit 2 ;;
    esac
    shift
done
case "$clove" in "" | /*) ;; *) clove="$(pwd)/$clove" ;; esac
case "$out" in "" | /*) ;; *) out="$(pwd)/$out" ;; esac

# 1. Off Linux: the same run inside the CI image. The repository (and a
#    --clove binary's folder) are mounted at the same paths, so every path
#    means the same thing on both sides. --init: xvfb-run waits for a signal
#    that never comes when it is the container's PID 1.
if [ -z "${GOLDEN_IN_DOCKER:-}" ] && { [ "$(uname -s)" != Linux ] || [ "${GOLDEN_DOCKER:-0}" = 1 ]; }; then
    command -v docker > /dev/null || { echo "run_golden: needs Docker off Linux; it never runs clove here" >&2; exit 2; }
    set -- --tolerance "$tolerance" --frame "$frame"
    [ "$threed" = 1 ] && set -- "$@" --3d
    [ "$update" = 1 ] && set -- "$@" --update
    [ -n "$only" ] && set -- "$@" --only "$only"
    [ -n "$out" ] && set -- "$@" --out "$out"
    mounts="-v $root:$root"
    for dir in "$out" "${GOLDEN_BUILD:-}"; do
        case "$dir" in "" | "$root" | "$root"/*) ;; *) mkdir -p "$dir"; mounts="$mounts -v $dir:$dir" ;; esac
    done
    if [ -n "$clove" ]; then
        set -- "$@" --clove "$clove"
        mounts="$mounts -v $(dirname "$clove"):$(dirname "$clove"):ro"
    fi
    # shellcheck disable=SC2086 # $mounts is a list of options
    exec docker run --rm --init $mounts -w "$root" -e GOLDEN_IN_DOCKER=1 -e GOLDEN_BUILD \
        -e JOBS "${GOLDEN_IMAGE:-clove-ci-u24:latest}" sh "$here/run_golden.sh" "$@"
fi
[ "$(uname -s)" = Linux ] || { echo "run_golden: Linux only" >&2; exit 2; }

# 2. A display: always an Xvfb of our own, even on a Linux desktop with a
#    display of its own, so no window reaches anyone's screen and every run
#    draws into the same kind of framebuffer.
if [ -z "${GOLDEN_UNDER_XVFB:-}" ]; then
    command -v xvfb-run > /dev/null || { echo "run_golden: needs xvfb-run (package xvfb)" >&2; exit 2; }
    set -- --tolerance "$tolerance" --frame "$frame"
    [ "$threed" = 1 ] && set -- "$@" --3d
    [ "$update" = 1 ] && set -- "$@" --update
    [ -n "$only" ] && set -- "$@" --only "$only"
    [ -n "$out" ] && set -- "$@" --out "$out"
    [ -n "$clove" ] && set -- "$@" --clove "$clove"
    export GOLDEN_UNDER_XVFB=1
    exec xvfb-run -a -s "-screen 0 1280x1024x24" sh "$here/run_golden.sh" "$@"
fi

build="${GOLDEN_BUILD:-$root/build/golden}"
out="${out:-$build/out}"
mkdir -p "$build" "$out"
jobs="${JOBS:-$(nproc 2> /dev/null || echo 4)}"

# 3. The engine, unless one was given, and the comparison tool.
if [ -z "$clove" ]; then
    mode=2d
    flag=OFF
    if [ "$threed" = 1 ]; then mode=3d; flag=ON; fi
    echo "run_golden: building clove ($mode) in $build/$mode"
    if ! cmake -S "$root" -B "$build/$mode" -DCMAKE_BUILD_TYPE=Release -DCLOVE_3D="$flag" \
        -DUSE_FH=ON -DUSE_LUA=OFF -DSTATIC_LIB=OFF -DBUILD_SHARED_LIBS=OFF \
        > "$build/$mode-configure.log" 2>&1; then
        tail -n 30 "$build/$mode-configure.log" >&2
        exit 1
    fi
    if ! cmake --build "$build/$mode" --target clove -j "$jobs" > "$build/$mode-build.log" 2>&1; then
        tail -n 30 "$build/$mode-build.log" >&2
        exit 1
    fi
    clove="$build/$mode/clove"
    # What it needs to start: libGL.so.1 and the C library, nothing a player
    # may lack (tests/linux_libs/check.sh). It runs nothing.
    sh "$root/tests/linux_libs/check.sh" "$clove"
fi
[ -x "$clove" ] || { echo "run_golden: no clove at $clove" >&2; exit 2; }
compare="$build/golden-compare"
"${CC:-cc}" -std=c99 -O2 -w -o "$compare" "$here/compare.c" -lm

channel=${tolerance%%:*}
percent=0
case "$tolerance" in *:*) percent=${tolerance#*:} ;; esac

# 4. Every scene: a folder of its own with the scene as main.fh, the shared
#    golden.fh and config.fh, and the assets; one run; frame $frame written
#    as a PNG. CLOVE_HIDDEN=0: the expected pictures were drawn in a window
#    (on Xvfb), and a hidden run draws into another framebuffer, where an odd
#    pixel on a triangle's edge may fall the other way.
work="$build/work"
rm -rf "$work"
mkdir -p "$work"
passed=0
failed=0
skipped=0
renderer=""
for scene in "$here"/scenes/*.fh; do
    name=$(basename "$scene" .fh)
    if [ -n "$only" ] && [ "$name" != "$only" ]; then continue; fi
    case "$name" in
        3d_*) if [ "$threed" != 1 ]; then skipped=$((skipped + 1)); continue; fi ;;
    esac
    dir="$work/$name"
    mkdir -p "$dir"
    cp "$scene" "$dir/main.fh"
    cp "$here/golden.fh" "$here/config.fh" "$dir/"
    cp -R "$here/assets" "$dir/assets"
    case "$name" in 3d_*) cp "$root/opt/packages/orbit/examples/3d/harbor.glb" "$dir/" ;; esac
    shot="$out/$name.png"
    rm -f "$shot" "$out/$name-diff.png" "$out/$name-noerror.png"
    code=0
    case "$name" in
        error_*)
            # The error screen photographs itself (CLOVE_ERROR_SCREENSHOT)
            # and the engine then exits with an error. CLOVE_SCREENSHOT only
            # ends a run whose script never fails.
            (cd "$dir" && env -u CLOVE_NO_ERROR_SCREEN SDL_AUDIO_DRIVER=dummy SDL_VIDEO_DRIVER=x11 \
                LIBGL_ALWAYS_SOFTWARE=1 CLOVE_HIDDEN=0 CLOVE_ERROR_SCREENSHOT="$shot" \
                CLOVE_SCREENSHOT="$out/$name-noerror.png" CLOVE_SCREENSHOT_FRAME=$((frame + 30)) \
                CLOVE_GOLDEN_FRAME="$frame" timeout 180 "$clove") > "$out/$name.log" 2>&1 || code=$?
            if [ -s "$shot" ] && [ "$code" -ne 0 ] && [ "$code" -ne 124 ]; then code=0; fi
            ;;
        *)
            (cd "$dir" && env SDL_AUDIO_DRIVER=dummy SDL_VIDEO_DRIVER=x11 LIBGL_ALWAYS_SOFTWARE=1 \
                CLOVE_HIDDEN=0 CLOVE_NO_ERROR_SCREEN=1 CLOVE_SCREENSHOT="$shot" \
                CLOVE_SCREENSHOT_FRAME="$frame" timeout 180 "$clove") > "$out/$name.log" 2>&1 || code=$?
            ;;
    esac
    if [ -z "$renderer" ]; then
        renderer=$(grep -E '^(OpenGL version|Renderer):' "$out/$name.log" || true)
    fi
    if [ "$code" -ne 0 ] || [ ! -s "$shot" ]; then
        echo "FAIL $name: did not render (exit $code), see $out/$name.log"
        failed=$((failed + 1))
        continue
    fi
    if [ "$update" = 1 ]; then
        cp "$shot" "$here/expected/$name.png"
        echo "recorded $name"
        passed=$((passed + 1))
        continue
    fi
    if [ ! -f "$here/expected/$name.png" ]; then
        echo "FAIL $name: no expected picture (record it with --update)"
        failed=$((failed + 1))
        continue
    fi
    if result=$("$compare" "$here/expected/$name.png" "$shot" "$out/$name-diff.png" "$channel" "$percent"); then
        echo "ok   $name: $result"
        passed=$((passed + 1))
    else
        echo "FAIL $name: $result; picture $shot, differences $out/$name-diff.png"
        failed=$((failed + 1))
    fi
done

# 5. Which GL drew them. Bit-exact pictures hold only for the renderer they
#    were recorded with; a different one is reported, not hidden.
printf '%s\n%s\n' "$renderer" "Machine: $(uname -m)" > "$out/RENDERER.txt"
other_renderer=0
if [ "$update" = 1 ] && [ -z "$only" ]; then
    cp "$out/RENDERER.txt" "$here/expected/RENDERER.txt"
elif [ -f "$here/expected/RENDERER.txt" ] && ! cmp -s "$out/RENDERER.txt" "$here/expected/RENDERER.txt"; then
    other_renderer=1
    echo "note: the expected pictures were drawn by"
    sed 's/^/    /' "$here/expected/RENDERER.txt"
    echo "and these by"
    sed 's/^/    /' "$out/RENDERER.txt"
    echo "Bit-exact comparison holds only on the same renderer; see tests/golden/README.md."
fi

if [ "$skipped" -gt 0 ]; then
    echo "run_golden: $passed passed, $failed failed, $skipped skipped (the 3d_* scenes need --3d)"
else
    echo "run_golden: $passed passed, $failed failed"
fi
if [ "$failed" -gt 0 ] && [ "$other_renderer" = 1 ]; then
    echo "run_golden: exit 3: the failures may be the other renderer's; look at the differences and re-record"
    exit 3
fi
[ "$failed" -eq 0 ]
