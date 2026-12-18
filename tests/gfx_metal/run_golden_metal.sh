#!/bin/sh
# Golden images on Metal: the scenes of tests/golden drawn by CLove's Metal
# backend on macOS and compared with tests/golden/expected (drawn by OpenGL on
# Mesa's llvmpipe) within a tolerance. docs/GRAPHICS_BACKEND.md, section 13.
#
#   tests/gfx_metal/run_golden_metal.sh [--clove PATH] [--only NAME]
#                                       [--tolerance CHANNEL[:PERCENT]]
#                                       [--frame N] [--out DIR] [--3d]
#
#   --clove PATH  a macOS clove built with -DCLOVE_GFX_METAL=ON to use instead
#                 of building one
#   --only NAME   one scene (its file name without .fh)
#   --tolerance   how far apart a channel may be, and how many percent of the
#                 pixels may be further (default 8:0.5, see below)
#   --frame N     which frame to photograph (default 4, as run_golden.sh)
#   --out DIR     pictures, logs and differences (default build/golden-metal/out)
#   --3d          also the 3d_* scenes (a clove built with -DCLOVE_3D=ON)
#
# Every run is hidden (CLOVE_HIDDEN=1: nothing on screen, no Dock icon, no
# focus taken), silent (dummy audio), on Metal (CLOVE_GFX=metal: no GL
# fallback) and under Metal's debug layer with its errors logged instead of
# aborting the process. A scene fails if it does not render, if its picture
# is further from the GL one than the tolerance, or if the debug layer logged
# an error. The default tolerance comes from the Metal backend's first runs:
# the same frame drawn by Metal and by llvmpipe differs where a nearest-
# filtered texture is sampled exactly on a texel edge, and on the edges of
# multisampled triangles (another sample pattern); 8/255 per channel and 0.5%
# of the pixels cover both. Every scene was also checked side by side once.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)
golden="$root/tests/golden"

clove=""
only=""
tolerance="8:0.5"
frame="${GOLDEN_FRAME:-4}"
out=""
threed=0
while [ $# -gt 0 ]; do
    case "$1" in
        --clove) clove=$2; shift ;;
        --only) only=$2; shift ;;
        --tolerance) tolerance=$2; shift ;;
        --frame) frame=$2; shift ;;
        --out) out=$2; shift ;;
        --3d) threed=1 ;;
        -h|--help) sed -n '2,29p' "$0" | sed 's/^# \{0,1\}//'; exit 0 ;;
        *) echo "run_golden_metal: unknown option $1" >&2; exit 2 ;;
    esac
    shift
done
[ "$(uname -s)" = Darwin ] || { echo "run_golden_metal: macOS only" >&2; exit 2; }

build="${GOLDEN_BUILD:-$root/build/golden-metal}"
out="${out:-$build/out}"
mkdir -p "$build" "$out"
jobs="${JOBS:-$(sysctl -n hw.ncpu 2> /dev/null || echo 4)}"

# The engine, unless one was given, and the comparison tool.
if [ -z "$clove" ]; then
    flag=OFF
    [ "$threed" = 1 ] && flag=ON
    echo "run_golden_metal: building clove with Metal in $build/engine"
    if ! cmake -S "$root" -B "$build/engine" -DCMAKE_BUILD_TYPE=Release -DCLOVE_3D="$flag" \
        -DCLOVE_GFX_METAL=ON -DUSE_FH=ON -DUSE_LUA=OFF -DSTATIC_LIB=OFF \
        -DBUILD_SHARED_LIBS=OFF > "$build/configure.log" 2>&1; then
        tail -n 30 "$build/configure.log" >&2
        exit 1
    fi
    if ! cmake --build "$build/engine" --target clove -j "$jobs" > "$build/build.log" 2>&1; then
        tail -n 30 "$build/build.log" >&2
        exit 1
    fi
    clove="$build/engine/clove"
fi
case "$clove" in /*) ;; *) clove="$(pwd)/$clove" ;; esac
[ -x "$clove" ] || { echo "run_golden_metal: no clove at $clove" >&2; exit 2; }
compare="$build/golden-compare"
"${CC:-cc}" -std=c99 -O2 -w -o "$compare" "$golden/compare.c" -lm

channel=${tolerance%%:*}
percent=0
case "$tolerance" in *:*) percent=${tolerance#*:} ;; esac

# macOS has no timeout(1); perl's alarm ends a scene that hangs.
run_scene() {
    (cd "$1" && env SDL_AUDIO_DRIVER=dummy CLOVE_HIDDEN=1 CLOVE_GFX=metal \
        CLOVE_NO_ERROR_SCREEN=1 MTL_DEBUG_LAYER=1 MTL_DEBUG_LAYER_ERROR_MODE=nslog \
        MTL_DEBUG_LAYER_WARNING_MODE=ignore CLOVE_SCREENSHOT="$2" \
        CLOVE_SCREENSHOT_FRAME="$frame" perl -e 'alarm shift; exec @ARGV' 180 "$clove")
}

work="$build/work"
rm -rf "$work"
mkdir -p "$work"
passed=0
failed=0
for scene in "$golden"/scenes/*.fh; do
    name=$(basename "$scene" .fh)
    if [ -n "$only" ] && [ "$name" != "$only" ]; then continue; fi
    case "$name" in 3d_*) [ "$threed" = 1 ] || continue ;; esac
    dir="$work/$name"
    mkdir -p "$dir"
    cp "$scene" "$dir/main.fh"
    cp "$golden/golden.fh" "$golden/config.fh" "$dir/"
    cp -R "$golden/assets" "$dir/assets"
    case "$name" in 3d_*) cp "$root/opt/packages/orbit/examples/3d/harbor.glb" "$dir/" ;; esac
    shot="$out/$name.png"
    rm -f "$shot" "$out/$name-diff.png"
    code=0
    run_scene "$dir" "$shot" > "$out/$name.log" 2>&1 || code=$?
    if [ "$code" -ne 0 ] || [ ! -s "$shot" ]; then
        echo "FAIL $name: did not render (exit $code), see $out/$name.log"
        failed=$((failed + 1))
        continue
    fi
    # Warnings are ignored above, so anything the debug layer logs is an error:
    # "<Call> Validation" over each message, or a failed assertion ("Metal API
    # Validation Enabled" is only its banner).
    if grep -v "Metal API Validation Enabled" "$out/$name.log" |
        grep -qE "failed assertion|[A-Za-z] Validation$"; then
        echo "FAIL $name: Metal's debug layer logged an error, see $out/$name.log"
        failed=$((failed + 1))
        continue
    fi
    if result=$("$compare" "$golden/expected/$name.png" "$shot" "$out/$name-diff.png" "$channel" "$percent"); then
        echo "ok   $name: $result"
        passed=$((passed + 1))
    else
        echo "FAIL $name: $result; picture $shot, differences $out/$name-diff.png"
        failed=$((failed + 1))
    fi
done
echo "run_golden_metal: $passed passed, $failed failed (tolerance $channel:$percent%)"
[ "$failed" -eq 0 ]
