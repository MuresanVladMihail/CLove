#!/bin/sh
# The GL call stream of every golden scene, drawn by two clove builds, side
# by side: phase 0b-c's local gate (docs/GRAPHICS_BACKEND.md §13). The
# goldens show that the pictures are the same; this shows what GL was told,
# so a state left differently, which a later scene or a game would expose,
# shows too.
#
#   tests/golden/call_stream.sh BASE_CLOVE HEAD_CLOVE [--3d] [--only NAME] [--out DIR]
#
# BASE_CLOVE and HEAD_CLOVE are Linux clove builds, typically master's and
# the branch's, as run_golden.sh builds them (build/golden/2d/clove; with
# --3d, build/golden/3d/clove). Linux only, inside the CI image, with
# apitrace and python3:
#
#   docker run --rm --init -v "$PWD:/w" -v "$BASE:/base" -w /w clove-ci-u24:latest sh -c '
#       apt-get update -qq && apt-get install -y -qq --no-install-recommends apitrace python3 &&
#       xvfb-run -a -s "-screen 0 1280x1024x24" sh tests/golden/call_stream.sh \
#           /base/build/golden/2d/clove build/golden/2d/clove'
#
# Each scene runs under `apitrace trace` exactly as run_golden.sh runs it
# (the same environment, frame and screenshot), is dumped, and is
# normalised by call_stream_normalise.py: GL object names numbered in the
# order they are made, pointers dropped. Then the two are diffed. Output:
# <out>/<scene>.diff for each scene that differs, and a summary line per
# scene. Exit status: 0 when every scene's stream is identical, 1 when one
# differs (which is not a failure by itself: each difference has to be
# one of §5.14's deliberate changes, said so in the PR), 2 on a setup error.
set -eu
here=$(cd "$(dirname "$0")" && pwd)

[ $# -ge 2 ] || { sed -n '2,15p' "$0" | sed 's/^# \{0,1\}//'; exit 2; }
base=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
head=$(cd "$(dirname "$2")" && pwd)/$(basename "$2")
shift 2
out="$PWD/build/golden/call-stream"
golden_args=""
while [ $# -gt 0 ]; do
    case "$1" in
        --3d) golden_args="$golden_args --3d"; shift ;;
        --only) golden_args="$golden_args --only $2"; shift 2 ;;
        --out) out=$2; shift 2 ;;
        *) echo "call_stream: unknown argument '$1'" >&2; exit 2 ;;
    esac
done
for tool in apitrace python3 xvfb-run; do
    command -v "$tool" > /dev/null || { echo "call_stream: needs $tool (Linux, the CI image)" >&2; exit 2; }
done
[ -x "$base" ] && [ -x "$head" ] || { echo "call_stream: no clove at $base or $head" >&2; exit 2; }
rm -rf "$out"
mkdir -p "$out"

# One side: every scene through run_golden.sh with a wrapper that runs clove
# under apitrace, one trace per scene (the scene's folder is named after it).
trace_side() { # <side> <clove>
    mkdir -p "$out/$1"
    cat > "$out/$1/clove" << EOF
#!/bin/sh
exec apitrace trace --output="$out/$1/\$(basename "\$PWD").trace" "$2" "\$@" 2>> "$out/$1/apitrace.log"
EOF
    chmod +x "$out/$1/clove"
    # shellcheck disable=SC2086 # $golden_args is a list of options
    sh "$here/run_golden.sh" --clove "$out/$1/clove" --out "$out/$1/golden" $golden_args \
        > "$out/$1/golden.log" 2>&1 || true
    for trace in "$out/$1"/*.trace; do
        [ -e "$trace" ] || continue
        apitrace dump --call-nos=no --thread-ids=no "$trace" 2> /dev/null |
            python3 -B "$here/call_stream_normalise.py" > "${trace%.trace}.calls"
    done
}
trace_side base "$base"
trace_side head "$head"

status=0
for calls in "$out"/base/*.calls; do
    [ -e "$calls" ] || { echo "call_stream: no trace was written (see $out/base/apitrace.log)" >&2; exit 2; }
    name=$(basename "$calls" .calls)
    if [ ! -f "$out/head/$name.calls" ]; then
        echo "differs  $name: no trace from HEAD_CLOVE"
        status=1
    elif diff -u "$calls" "$out/head/$name.calls" > "$out/$name.diff"; then
        rm -f "$out/$name.diff"
        echo "same     $name ($(wc -l < "$calls" | tr -d ' ') calls)"
    else
        echo "differs  $name: $(grep -c '^[-+][^-+]' "$out/$name.diff") lines ($out/$name.diff)"
        status=1
    fi
done
exit $status
