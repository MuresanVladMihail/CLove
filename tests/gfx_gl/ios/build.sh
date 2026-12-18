#!/bin/sh
# Builds the GL backend's test driver for the iOS Simulator by hand, as the
# Metal backend's tests/gfx_metal/ios/build.sh does: no Xcode project, no
# CMake. GL ES 3.0 through EAGL (OpenGLES.framework, deprecated by Apple,
# not removed).
#
#   tests/gfx_gl/ios/build.sh <build-dir> <sdl-dir>
#
# <sdl-dir> holds a static SDL3 built for arm64-apple-ios16.0-simulator
# (lib/libSDL3.a), from src/3rdparty/SDL3. The result is
# <build-dir>/GfxGLTest.app, ad-hoc signed, for tests/gfx_gl/ios/run.sh.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../../.." && pwd)
mkdir -p "$1"
build=$(cd "$1" && pwd)
sdl=$(cd "$2" && pwd)
sdk=$(xcrun --sdk iphonesimulator --show-sdk-path)
flags="-target arm64-apple-ios16.0-simulator -isysroot $sdk -O2 -Wall -Wextra -std=c99"
inc="-I$root/src/3rdparty/SDL3/include -I$root/src/graphics/backend -I$root/tests/gfx_cases"

objs=""
cc() { # <source> [flags...]
    src=$1
    shift
    obj="$build/$(basename "$(dirname "$src")")_$(basename "$src" .c).o"
    # shellcheck disable=SC2086 # $flags and $inc are lists of options
    xcrun clang $flags $inc "$@" -c "$src" -o "$obj"
    objs="$objs $obj"
}

cc "$root/src/graphics/backend/gl/gl_backend.c" -DGLES_SILENCE_DEPRECATION
cc "$root/tests/gfx_gl/main.c" -Dmain=gfx_gl_main
cc "$here/main_ios.c"
for f in "$root"/tests/gfx_cases/*.c "$root"/tests/gfx_cases/spike/*.c; do
    cc "$f"
done

app="$build/GfxGLTest.app"
rm -rf "$app"
mkdir -p "$app"
# shellcheck disable=SC2086
xcrun clang $flags $objs "$sdl/lib/libSDL3.a" \
    -framework UIKit -framework Foundation -framework QuartzCore -framework Metal \
    -framework CoreGraphics -framework CoreVideo -framework AVFoundation -framework AudioToolbox \
    -framework CoreAudio -framework CoreMotion -framework CoreHaptics -framework GameController \
    -framework IOKit -framework OpenGLES -framework UniformTypeIdentifiers \
    -framework CoreBluetooth -framework CoreMedia \
    -o "$app/GfxGLTest"
cp "$root/tests/gfx_cases/spike/reference_gl.png" "$app/"
cat > "$app/Info.plist" << 'PLIST'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
<key>CFBundleIdentifier</key><string>org.clove.gfxgltest</string>
<key>CFBundleExecutable</key><string>GfxGLTest</string>
<key>CFBundleName</key><string>GfxGLTest</string>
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
