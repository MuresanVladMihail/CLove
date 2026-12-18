#!/bin/sh
# Builds and runs the Metal backend's test driver, hidden and windowless.
#
#   tests/gfx_metal/run.sh [build-dir] [gfx_metal_test arguments...]
#
# macOS only. No window is ever shown: the driver starts SDL as a background
# app without video, and init() gets CLOVE_GFX_WINDOW_HIDDEN. Audio is the
# dummy driver. The Metal debug layer is on and logs instead of aborting, so a
# validation error cannot put a crash dialog on the screen. Shader validation
# (MTL_SHADER_VALIDATION=1) is opt-in on macOS and never used in the iOS
# Simulator, where it crashes Apple's compiler service.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)
build=${1:-"$root/build/metal"}
[ $# -gt 0 ] && shift

if [ "$(uname)" != Darwin ]; then
    echo "gfx_metal: macOS only" >&2
    exit 1
fi

[ -f "$build/CMakeCache.txt" ] || cmake -S "$root" -B "$build" -DCMAKE_BUILD_TYPE=Release -DCLOVE_GFX_METAL=ON
cmake --build "$build" --target gfx_metal_test -j "$(sysctl -n hw.ncpu)"

out="$build/gfx_metal_out"
mkdir -p "$out"
SDL_AUDIO_DRIVER=dummy \
MTL_DEBUG_LAYER=${MTL_DEBUG_LAYER:-1} \
MTL_DEBUG_LAYER_ERROR_MODE=nslog \
MTL_DEBUG_LAYER_WARNING_MODE=nslog \
    "$build/gfx_metal_test" --out "$out" "$@"
