#!/bin/sh
# Builds the Metal backend's test driver for the iOS Simulator by hand, the
# way the Metal spikes did: no Xcode project, no CMake.
#
#   tests/gfx_metal/ios/build.sh <build-dir> <deps>
#
# <deps> holds static SDL3, glslang and SPIRV-Cross built for
# arm64-apple-ios16.0-simulator (include/ and lib/). The result is
# <build-dir>/gfx_metal_test_ios, to be wrapped in an .app and launched with
# simctl in a headless simulator. Never run the Simulator with
# MTL_SHADER_VALIDATION=1: it crashes Apple's compiler service.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../../.." && pwd)
mkdir -p "$1"
build=$(cd "$1" && pwd)
deps=$(cd "$2" && pwd)
sdk=$(xcrun --sdk iphonesimulator --show-sdk-path)
flags="-target arm64-apple-ios16.0-simulator -isysroot $sdk -O2 -Wall -Wextra"
inc="-I$deps/include -I$deps/include/spirv_cross -I$root/src/graphics/backend -I$root/src/graphics/shaderxc -I$root/tests/gfx_metal"

cc() { # <source> <object> [flags...]
    src=$1
    obj=$2
    shift 2
    xcrun clang $flags $inc "$@" -c "$src" -o "$build/$obj"
}

cc "$root/src/graphics/backend/metal/metal_backend.m" metal_backend.o -x objective-c -fobjc-arc -std=gnu17
cc "$root/src/graphics/shaderxc/shaderxc.c" shaderxc.o -std=c99
cc "$root/tests/gfx_metal/gfx_metal_test.c" gfx_metal_test.o -std=c99 -Dmain=gfx_metal_main
objs="metal_backend.o shaderxc.o gfx_metal_test.o"
for f in "$root"/tests/gfx_metal/test_*.c "$root"/tests/gfx_metal/spike/*.c "$here/main_ios.c"; do
    o=$(basename "$f" .c).o
    cc "$f" "$o" -std=c99
    objs="$objs $o"
done

cd "$build"
# shellcheck disable=SC2086
xcrun clang $flags $objs -L"$deps/lib" -lSDL3 \
    -lglslang -lglslang-default-resource-limits -lspirv-cross-c -lspirv-cross-msl \
    -lspirv-cross-glsl -lspirv-cross-reflect -lspirv-cross-core -lc++ \
    -framework UIKit -framework Foundation -framework QuartzCore -framework Metal \
    -framework CoreGraphics -framework CoreVideo -framework AVFoundation -framework AudioToolbox \
    -framework CoreAudio -framework CoreMotion -framework CoreHaptics -framework GameController \
    -framework IOKit -framework OpenGLES -framework UniformTypeIdentifiers \
    -framework CoreBluetooth -framework CoreMedia \
    -o gfx_metal_test_ios
echo "$build/gfx_metal_test_ios"
