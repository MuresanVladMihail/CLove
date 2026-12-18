#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
ROOT="$PWD"
ENGINE="$(cd ../../../.. && pwd)"
mkdir -p captures
export SDL_AUDIODRIVER=dummy CLOVE_NO_ERROR_SCREEN=1 CLOVE_SCREENSHOT_FRAME=6
export ATELIER_VIEW="${1:-home}" CLOVE_SCREENSHOT="$ROOT/captures/${1:-home}.png"
if [ "${2:-}" = zip ]; then
  T=$(mktemp -d)
  trap 'cd "$ROOT" && python3 -c "import shutil,sys; shutil.rmtree(sys.argv[1])" "$T"' EXIT
  ditto -x -k "$ROOT/Artisan-Workshop-Mac-arm64.zip" "$T"
  cd "$T"
  codesign --verify --strict "Artisan Workshop.app"
  "$T/Artisan Workshop.app/Contents/MacOS/Artisan Workshop"
  exit
fi
if [ "${2:-}" = app ]; then
  exec "$ROOT/Artisan Workshop.app/Contents/MacOS/Artisan Workshop"
fi
cd game
exec "$ENGINE/build/clove"
