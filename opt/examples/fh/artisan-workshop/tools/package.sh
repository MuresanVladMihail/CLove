#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
ENGINE="$(cd ../../../.. && pwd)"
stage=$(mktemp -d "$PWD/.package.XXXXXX")
trap 'python3 -c "import shutil,sys; shutil.rmtree(sys.argv[1])" "$stage"' EXIT
name="Artisan Workshop.app"
archive="Artisan-Workshop-Mac-arm64.zip"
app="$stage/$name"
lipo "$ENGINE/build/clove" -verify_arch arm64
python3 -c 'import json; d=json.load(open("game/library.json")); assert not d["works"] and not d["colours"]'

res="$app/Contents/Resources"
exe="$app/Contents/MacOS/Artisan Workshop"
mkdir -p "$res/licenses" "$app/Contents/MacOS"
cp "$ENGINE/build/clove" "$exe"
cp -R game/. "$res/"
cp art/Workshop.icns "$res/"
cp -R "$ENGINE/licenses/" "$res/licenses/"
cp "$ENGINE/LICENSE.md" "$res/licenses/CLove"
for dep in box2d box3d FH cgltf; do
    cp "$ENGINE/src/3rdparty/$dep/LICENSE" "$res/licenses/$dep"
done
cp "$ENGINE/src/3rdparty/SDL3/LICENSE.txt" "$res/licenses/SDL3"
cat > "$app/Contents/Info.plist" <<'PLIST'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
 <key>CFBundleName</key><string>Artisan Workshop</string>
 <key>CFBundleDisplayName</key><string>Artisan Workshop</string>
 <key>CFBundleExecutable</key><string>Artisan Workshop</string>
 <key>CFBundleIconFile</key><string>Workshop.icns</string>
 <key>CFBundleIdentifier</key><string>local.clove.artisan-workshop</string>
 <key>CFBundlePackageType</key><string>APPL</string>
 <key>CFBundleShortVersionString</key><string>0.3.0</string>
 <key>CFBundleVersion</key><string>3</string>
 <key>NSHighResolutionCapable</key><true/>
</dict>
</plist>
PLIST
plutil -lint "$app/Contents/Info.plist"
codesign --force --sign - "$app"
codesign --verify --strict "$app"
ditto -c -k --keepParent "$app" "$stage/$archive"
unzip -tq "$stage/$archive"
if [ -e "$name" ]; then
    mkdir -p previous
    backup=$(mktemp -d "previous/build.XXXXXX")
    mv "$name" "$backup/"
fi
mv "$app" "$name"
mv "$stage/$archive" "$archive"
