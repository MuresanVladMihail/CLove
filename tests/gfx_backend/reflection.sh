#!/bin/sh
# What the GL and the Metal backends reflect of every shader the goldens and
# the FH suite make (docs/GRAPHICS_BACKEND.md 11): each scene and test runs
# hidden (CLOVE_HIDDEN=1, nothing on screen) with CLOVE_SHADER_DUMP, then
# gfx_reflection_test compares the two backends' reflections of them.
# macOS only.
#
#   tests/gfx_backend/reflection.sh CLOVE GFX_REFLECTION_TEST
set -eu
root=$(cd "$(dirname "$0")/../.." && pwd)
clove=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
compare=$(cd "$(dirname "$2")" && pwd)/$(basename "$2")
work=$(mktemp -d "${TMPDIR:-/tmp}/clove-reflection.XXXXXX")
trap 'rm -rf "$work"' EXIT
mkdir -p "$work/dump"
export SDL_AUDIO_DRIVER=dummy CLOVE_HIDDEN=1 CLOVE_NO_ERROR_SCREEN=1 CLOVE_SHADER_DUMP="$work/dump"
# A run that hangs is cut short: only the shaders it made matter.
run() { (cd "$1" && timeout 60 "$clove" > /dev/null 2>&1) || true; }
for scene in "$root"/tests/golden/scenes/*.fh; do
    dir="$work/scene"
    rm -rf "$dir" && mkdir -p "$dir"
    cp "$scene" "$dir/main.fh"
    cp "$root/tests/golden/golden.fh" "$root/tests/golden/config.fh" "$dir/"
    cp -R "$root/tests/golden/assets" "$dir/assets"
    CLOVE_SCREENSHOT="$work/shot.png" CLOVE_SCREENSHOT_FRAME=4 run "$dir"
done
for test in "$root"/tests/fh/test_*.fh; do
    dir="$work/test"
    rm -rf "$dir" && mkdir -p "$dir"
    cp "$test" "$dir/main.fh"
    name=$(basename "$test" .fh)
    [ -f "$root/tests/fh/configs/$name.fh" ] && cp "$root/tests/fh/configs/$name.fh" "$dir/config.fh"
    cp -R "$root/tests/fh/assets" "$dir/assets"
    [ -d "$root/opt/packages" ] && cp -R "$root/opt/packages" "$dir/packages"
    run "$dir"
done
echo "reflection: $(ls "$work/dump" | sed 's/\..*//' | sort -u | wc -l | tr -d ' ') shaders from the goldens and the FH suite"
"$compare" "$work/dump"
