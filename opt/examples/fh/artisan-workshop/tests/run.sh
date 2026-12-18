#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
ROOT="$PWD"
ENGINE="$(cd ../../../.. && pwd)"
mkdir -p captures
T=$(mktemp -d)
trap 'cd "$ROOT" && python3 -c "import shutil,sys; shutil.rmtree(sys.argv[1])" "$T"' EXIT
cp -R game/. "$T/"
cp tests/route.fh "$T/"
export SDL_AUDIODRIVER=dummy CLOVE_NO_ERROR_SCREEN=1 CLOVE_SCREENSHOT_FRAME=28
export ATELIER_VIEW="${1:-route}" CLOVE_SCREENSHOT="$ROOT/captures/${1:-route}.png"
cd "$T"
sed -i '' -e '1i\
include "route.fh"
' -e '/    return g;/i\
    checkRoute(g,viewName);
' main.fh
if [ "$ATELIER_VIEW" = coat ] || [ "$ATELIER_VIEW" = sander ]; then
    sed -i '' -e '/    if (g.hold!="")/i\
    g.x=467+220*clamp01((g.clock-4.14)*2);g.y=g.lastY;if (g.hold=="sand") { g.y=394; }
' main.fh
fi
if [ "$ATELIER_VIEW" = wide ]; then
    sed -i '' -e 's/1280/1152/' -e 's/800/648/' config.fh
fi
if [ "$ATELIER_VIEW" = narrow ]; then
    sed -i '' -e 's/1280/984/' -e 's/800/632/' config.fh
fi
"$ENGINE/build/clove" >log 2>&1 || { cat log; exit 1; }
cat log
case "$ATELIER_VIEW" in
    route|wide|narrow|catalog) grep -q ATELIER_ROUTE_OK log ;;
esac
