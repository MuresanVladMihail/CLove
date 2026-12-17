#!/bin/sh
# A runnable copy for the Mac bundle, profiling and disposable test scenes.
# Keep the package selection explicit so other examples cannot leak in.
set -eu
game=$1
dest=$2
mkdir -p "$dest/packages/orbit" "$dest/packages/editor" "$dest/scripts"
cp "$game/main.fh" "$game/config.fh" "$game/icon.png" "$dest/"
cp "$game"/packages/orbit/*.fh "$dest/packages/orbit/"
cp "$game/packages/editor/history.fh" "$dest/packages/editor/"
cp "$game/scripts/porter.fh" "$dest/scripts/"
for dir in game models audio data; do
    mkdir -p "$dest/$dir"
    cp -R "$game/$dir/." "$dest/$dir/"
done
