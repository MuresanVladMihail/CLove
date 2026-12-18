#!/bin/sh
# Builds the Metal backend's test driver for the iOS Simulator by hand, the
# way the Metal spikes did: no Xcode project, no CMake.
#
#   tests/gfx_metal/ios/build.sh <build-dir> <deps>
#
# <deps> holds static SDL3, glslang and SPIRV-Cross built for
# arm64-apple-ios16.0-simulator (include/ and lib/). The result is
# <build-dir>/GfxMetalTest.app, ad-hoc signed, for tests/gfx_metal/ios/run.sh.
# Never run the Simulator with MTL_SHADER_VALIDATION=1: it crashes Apple's
# compiler service.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../../.." && pwd)
mkdir -p "$1"
build=$(cd "$1" && pwd)
deps=$(cd "$2" && pwd)
sdk=$(xcrun --sdk iphonesimulator --show-sdk-path)
flags="-target arm64-apple-ios16.0-simulator -isysroot $sdk -O2 -Wall -Wextra"
inc="-I$root/src/3rdparty/SDL3/include -I$deps/include -I$deps/include/spirv_cross -I$root/src/graphics/backend -I$root/src/graphics/shaderxc -I$root/tests/gfx_cases"

objs=""
cc() { # <source> [flags...]
    src=$1
    shift
    obj="$build/$(basename "$(dirname "$src")")_$(basename "$src" | tr . _).o"
    # shellcheck disable=SC2086 # $flags and $inc are lists of options
    xcrun clang $flags $inc "$@" -c "$src" -o "$obj"
    objs="$objs $obj"
}

cc "$root/src/graphics/backend/metal/metal_backend.m" -x objective-c -fobjc-arc -std=gnu17
cc "$root/src/graphics/shaderxc/shaderxc.c" -std=c99
cc "$root/tests/gfx_metal/main.c" -std=c99 -Dmain=gfx_metal_main
cc "$here/main_ios.c" -std=c99
for f in "$root"/tests/gfx_cases/*.c "$root"/tests/gfx_cases/spike/*.c; do
    cc "$f" -std=c99
done

app="$build/GfxMetalTest.app"
rm -rf "$app"
mkdir -p "$app"
# shellcheck disable=SC2086
xcrun clang $flags $objs -L"$deps/lib" -lSDL3 \
    -lglslang -lglslang-default-resource-limits -lspirv-cross-c -lspirv-cross-msl \
    -lspirv-cross-glsl -lspirv-cross-reflect -lspirv-cross-core -lc++ \
    -framework UIKit -framework Foundation -framework QuartzCore -framework Metal \
    -framework CoreGraphics -framework CoreVideo -framework AVFoundation -framework AudioToolbox \
    -framework CoreAudio -framework CoreMotion -framework CoreHaptics -framework GameController \
    -framework IOKit -framework OpenGLES -framework UniformTypeIdentifiers \
    -framework CoreBluetooth -framework CoreMedia \
    -o "$app/GfxMetalTest"
cp "$root/tests/gfx_cases/spike/reference_gl.png" "$app/"
cat > "$app/Info.plist" << 'PLIST'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
<key>CFBundleIdentifier</key><string>org.clove.gfxmetaltest</string>
<key>CFBundleExecutable</key><string>GfxMetalTest</string>
<key>CFBundleName</key><string>GfxMetalTest</string>
<key>CFBundlePackageType</key><string>APPL</string>
<key>CFBundleVersion</key><string>1</string>
<key>CFBundleShortVersionString</key><string>1.0</string>
<key>CFBundleSupportedPlatforms</key><array><string>iPhoneSimulator</string></array>
<key>MinimumOSVersion</key><string>16.0</string>
<key>LSRequiresIPhoneOS</key><true/>
<key>UIDeviceFamily</key><array><integer>1</integer><integer>2</integer></array>
<key>UILaunchScreen</key><dict/>
<key>UIRequiresFullScreen</key><true/>
<key>UIStatusBarHidden</key><true/>
<key>UIFileSharingEnabled</key><true/>
</dict></plist>
PLIST
codesign -f -s - "$app" > /dev/null 2>&1
echo "$app"
