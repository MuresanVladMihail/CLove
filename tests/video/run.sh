#!/bin/sh
# love.video end to end on macOS, hidden and silent: tests/video/main.fh writes
# files, tests/video/check.m reads them back.
#
#   tests/video/run.sh path/to/clove [out-dir]
set -eu
here=$(cd "$(dirname "$0")" && pwd)
bin=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
out=${2:-$(dirname "$bin")/video}

if [ "$(uname)" != Darwin ]; then
    echo "tests/video: macOS only" >&2
    exit 1
fi
rm -rf "$out" && mkdir -p "$out"
out=$(cd "$out" && pwd)
clang -fobjc-arc -Wall -Wextra -O2 -o "$out/check_video" "$here/check.m" \
    -framework AVFoundation -framework CoreMedia -framework CoreVideo -framework Foundation

run() { # case out-file [VAR=value ...]
    case=$1
    file=$2
    shift 2
    (cd "$here" && env SDL_AUDIO_DRIVER=dummy "$@" CLOVE_HIDDEN=1 CLOVE_NO_ERROR_SCREEN=1 \
        VIDEO_CASE="$case" VIDEO_OUT="$file" "$bin") > "$out/$case.log" 2>&1 ||
        { cat "$out/$case.log"; echo "video $case: the game failed" >&2; exit 1; }
    grep -q CLOVE_TEST_OK "$out/$case.log" || { cat "$out/$case.log"; exit 1; }
    grep "^reason: " "$out/$case.log" || true
    echo "video $case: written"
}
check() { "$out/check_video" "$@"; }
nothing_in() { # folder: neither a video nor what was to become one
    left=$(find "$1" -type f)
    [ -z "$left" ] || { echo "left behind: $left" >&2; exit 1; }
}

run click "$out/click.mp4"
check "$out/click.mp4" 320 480 30 30 first=ff0000 last=00ff00 flash=15 sound=click
run music "$out/new/folder/music.mp4"
check "$out/new/folder/music.mp4" 320 480 150 30 sound=always
run restart "$out/restart.mp4"
check "$out/restart.mp4" 320 480 30 30 first=ff0000 last=ff0000 sound=always
# No audio device: a video with a silent track.
run silent "$out/silent.mp4" SDL_AUDIO_DRIVER=nosuchdriver
check "$out/silent.mp4" 320 480 30 30 first=ff0000 last=00ff00 flash=15 sound=never
# The device hears nothing of the click: SDL writes what it would play to a file.
run silent "$out/unheard.mp4" SDL_AUDIO_DRIVER=disk SDL_AUDIO_DISK_OUTPUT_FILE="$out/device.raw"
check "$out/unheard.mp4" 320 480 30 30 flash=15 sound=click
[ -s "$out/device.raw" ] || { echo "SDL wrote no device.raw" >&2; exit 1; }
[ "$(tr -d '\000' < "$out/device.raw" | wc -c)" -eq 0 ] ||
    { echo "the device played while the video was written" >&2; exit 1; }

for case in cancel quit; do
    mkdir "$out/$case"
    run $case "$out/$case/none.mp4"
    nothing_in "$out/$case"
done
# Ending the game while the file is being completed still completes it.
run quit_finishing "$out/quit.mp4"
check "$out/quit.mp4" 320 480 30 30 first=ff0000 last=00ff00 flash=15 sound=click

# The app sent to the background: only with the fixture of a test build
# (-DCLOVE_TEST_INPUT=ON), as tools/check.sh makes it.
if strings "$bin" | grep -q CLOVE_TEST_INPUT; then
    mkdir "$out/background"
    run background "$out/background/none.mp4" CLOVE_TEST_INPUT=lifecycle
    nothing_in "$out/background"
    run background_finishing "$out/background.mp4" CLOVE_TEST_INPUT=lifecycle
    check "$out/background.mp4" 320 480 30 30 first=ff0000 last=00ff00 flash=15 sound=click
fi

# A disk of 2 MB, not shown in the Finder, for a video that needs more.
disk="$out/disk"
mkdir "$disk"
hdiutil create -quiet -size 2m -fs HFS+ -volname CLoveVideoTest "$out/disk.dmg"
hdiutil attach -quiet -nobrowse -mountpoint "$disk" "$out/disk.dmg"
trap 'hdiutil detach -quiet -force "$disk"' EXIT
run full "$disk/none.mp4"
[ -z "$(ls "$disk" | grep mp4)" ] || { echo "a full disk left a file" >&2; exit 1; }
hdiutil detach -quiet "$disk"
trap - EXIT

mkdir "$out/locked"
chmod 500 "$out/locked"
run unwritable "$out/locked/none.mp4"
run unwritable "$out/locked/new/none.mp4"
run unwritable ../none.mp4
chmod 700 "$out/locked"
nothing_in "$out/locked"
find "$out" -name '*.part' | grep . && { echo "a partial file was left" >&2; exit 1; }
echo VIDEO_TEST_OK
