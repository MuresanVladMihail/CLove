#!/bin/sh
# love.video's encoder with frames from the Metal backend, windowless: writes
# a second of video, reads it back, and measures the read-back of 1080 x 1920.
#
#   tests/video/run_metal.sh [build-dir]
set -eu
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)
build=${1:-"$root/build/metal"}
[ -f "$build/CMakeCache.txt" ] || cmake -S "$root" -B "$build" -DCMAKE_BUILD_TYPE=Release -DCLOVE_GFX_METAL=ON
cmake --build "$build" --target video_metal_test -j "$(sysctl -n hw.ncpu)"
out="$build/video_out"
rm -rf "$out" && mkdir -p "$out"
clang -fobjc-arc -Wall -Wextra -O2 -o "$out/check_video" "$here/check.m" \
    -framework AVFoundation -framework CoreMedia -framework CoreVideo -framework Foundation
export SDL_AUDIO_DRIVER=dummy CLOVE_HIDDEN=1
"$build/video_metal_test" "$out/metal.mp4"
"$out/check_video" "$out/metal.mp4" 320 480 30 30 first=ff0000 last=00ff00 flash=15 sound=click
"$build/video_metal_test" --measure
echo VIDEO_METAL_TEST_OK
