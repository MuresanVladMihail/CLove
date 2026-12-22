#!/bin/bash
# love.video in the iOS Simulator: tests/video/main.fh writes a second of video
# into the app's save directory, and tests/video/check.m reads it on the Mac.
#
#   tests/video/run_ios.sh --device UDID [--build-dir DIR] [--out DIR]
#
# The simulator must be booted already (simctl boot: headless; this never opens
# Simulator.app) and is left as it was.
set -euo pipefail

here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)
device=""
build_dir="$root/build-ios-video"
out=""
while [ $# -gt 0 ]; do
    case "$1" in
        --device)    device=$2; shift 2 ;;
        --build-dir) build_dir=$2; shift 2 ;;
        --out)       out=$2; shift 2 ;;
        *) echo "run_ios.sh: unknown argument '$1'" >&2; exit 2 ;;
    esac
done
[ -n "$device" ] || { echo "run_ios.sh: pass --device <UDID> of a booted simulator" >&2; exit 2; }
out=${out:-$build_dir/video}
rm -rf "$out"
mkdir -p "$out"
bundle_id=org.clove.video
simctl=$(xcrun -f simctl)
pid=""
trap '[ -z "$pid" ] || kill "$pid" 2> /dev/null || true' EXIT

clang -fobjc-arc -Wall -Wextra -O2 -o "$out/check_video" "$here/check.m" \
    -framework AVFoundation -framework CoreMedia -framework CoreVideo -framework Foundation
"$root/platform/ios/build_ios.sh" --game "$here" --name CLoveVideo --display-name "CLove Video" \
    --bundle-id "$bundle_id" --build-dir "$build_dir" --device "$device" --no-run

# simctl itself, not through xcrun, as platform/ios/run_tests_sim.sh does.
SIMCTL_CHILD_VIDEO_CASE=click SIMCTL_CHILD_VIDEO_OUT=videos/click.mp4 \
SIMCTL_CHILD_CLOVE_NO_ERROR_SCREEN=1 SIMCTL_CHILD_SDL_AUDIO_DRIVER=dummy \
    "$simctl" launch --console-pty --terminate-running-process "$device" "$bundle_id" \
    > "$out/click.log" 2>&1 < /dev/null &
pid=$!
for _ in $(seq 300); do
    kill -0 "$pid" 2> /dev/null || break
    grep -aqE 'CLOVE_TEST_OK|^ERROR:' "$out/click.log" && break
    sleep 0.2
done
xcrun simctl terminate "$device" "$bundle_id" > /dev/null 2>&1 || true
grep -aq CLOVE_TEST_OK "$out/click.log" || { cat "$out/click.log"; echo "video ios: failed" >&2; exit 1; }

data=$(xcrun simctl get_app_container "$device" "$bundle_id" data)
[ -z "$(find "$data" -name '*.part')" ] || { echo "a partial file was left" >&2; exit 1; }
cp "$(find "$data" -path '*videos/click.mp4')" "$out/click.mp4"
"$out/check_video" "$out/click.mp4" 320 480 30 30 first=ff0000 last=00ff00 flash=15 sound=click
echo VIDEO_IOS_OK
