#!/bin/sh
# Run after the static macOS build in opt/examples/fh/aurelia/README.md.
set -eu
cd "$(dirname "$0")/.."
bin=build/clove
game=opt/examples/fh/aurelia
out=${1:-build/Aurelia.app}
if otool -L "$bin" | grep -q '@rpath'; then
    echo "Reconfigure with -DBUILD_SHARED_LIBS=OFF before packaging." >&2
    exit 1
fi
resources="$out/Contents/Resources"
mkdir -p "$resources/licenses" "$out/Contents/MacOS"
cp "$bin" "$out/Contents/MacOS/Aurelia"
mkdir -p "$resources/packages/orbit" "$resources/packages/editor"
cp opt/packages/editor/history.fh "$resources/packages/editor/"
cp opt/packages/orbit/*.fh "$resources/packages/orbit/"
cp "$game"/*.fh "$resources/"
mkdir -p "$resources/data"
cp -R "$game/data/." "$resources/data/"
mkdir -p "$resources/scripts"
cp "$game"/scripts/porter.fh "$resources/scripts/"
cp "$game"/duel_*.wav "$resources/"
for f in scan.wav link.wav icon.png aurelia.glb terrace.glb arena.glb maintenance.glb; do
    cp "$game/$f" "$resources/"
done
cp -R licenses/ "$resources/licenses/"
cp LICENSE.md "$resources/licenses/CLove"
for name in FH box2d box3d cgltf; do
    cp "src/3rdparty/$name/LICENSE" "$resources/licenses/$name"
done
cp src/3rdparty/SDL3/LICENSE.txt "$resources/licenses/SDL3"
cp "$game/README.md" "$resources/README.md"
cp "$game/Aurelia.icns" "$resources/"
cat > "$out/Contents/Info.plist" <<'PLIST'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
    <key>CFBundleName</key><string>Aurelia</string>
    <key>CFBundleDisplayName</key><string>Aurelia</string>
    <key>CFBundleExecutable</key><string>Aurelia</string>
    <key>CFBundleIconFile</key><string>Aurelia.icns</string>
    <key>CFBundleIdentifier</key><string>local.clove.aurelia</string>
    <key>CFBundlePackageType</key><string>APPL</string>
    <key>CFBundleShortVersionString</key><string>0.1.0</string>
    <key>CFBundleVersion</key><string>1</string>
    <key>NSHighResolutionCapable</key><true/>
</dict>
</plist>
PLIST
plutil -lint "$out/Contents/Info.plist"
codesign --force --sign - "$out"
codesign --verify --strict "$out"
