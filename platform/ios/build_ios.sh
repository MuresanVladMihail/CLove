#!/bin/bash
# ============================================================================
#  platform/ios/build_ios.sh -- build CLove as an iOS app with a game inside;
#  for the simulator, also install it and (optionally) launch it.
#
#    platform/ios/build_ios.sh [options] [VAR=value ...]
#
#  What goes in the app
#  --game DIR          game directory (main.fh ...) to bundle; default the demo
#                      in platform/ios/demo. Its .cloveignore (rsync exclude
#                      patterns) keeps files out; see platform/ios/bundle_game.sh
#  --name NAME         app + executable name, no spaces        default CLove
#  --display-name STR  name under the home-screen icon         default NAME
#  --bundle-id ID      CFBundleIdentifier                      default org.clove.app
#  --icon PNG          app icon, any size, pixel art welcome   default GAME/icon.png,
#                      else platform/ios/icon.png
#  --icon-background RRGGBB   behind transparent icon pixels   default 000000
#  --launch-color RRGGBB      launch screen colour             default 000000
#  --files             the app's Documents folder shows in the Files app
#                      (UIFileSharingEnabled): what the game writes there
#  --photos-text STR   why the app adds pictures to the player's photos; the
#                      share sheet (love.system.share) has "Save Image" with it
#  --orientation O     landscape, portrait or any          default c.orientation in
#                      GAME/config.fh when it is a plain string, else landscape
#  --version X.Y       CFBundleShortVersionString              default 1.0
#  --build-number N    CFBundleVersion                         default 1
#
#  How it is built
#  --3d                with the 3D scenes (CLOVE_3D: love.scene, love.model,
#                      GLB models, Box3D) on OpenGL ES 3.0
#  --sdk SDK           iphonesimulator (default) or iphoneos. iphoneos is an
#                      arm64 device build: compiled and linked, not signed
#                      (unless --team), not installed
#  --team ID           Apple developer team: sign automatically (device builds;
#                      lets Xcode create the provisioning profile)
#  --build-dir DIR     CMake build directory   default build-ios-sim / build-ios-device
#  --config CFG        Release | Debug         default Release
#
#  --cmake -DVAR=VAL   one more argument for CMake's configure; may be repeated
#
#  Where it runs (simulator only)
#  --device UDID       simulator to install on; default: the booted one if
#                      exactly one is booted (only when launching)
#  --no-run            build, and install if --device is given, but don't launch
#  --console           launch attached: the app's stdout/stderr appear here and
#                      the script returns when the app exits (Ctrl-C stops it).
#                      A game that ends (love.event.quit(), a script error)
#                      ends the app; one that runs on needs Ctrl-C or a
#                      timeout: perl -e 'alarm 120; exec @ARGV' ...
#  VAR=value           environment for the game, passed as SIMCTL_CHILD_VAR
#                      (e.g. STUCK_START=arena STUCK_AUTOPLAY=1 CLOVE_IOS_LOW_DPI=1)
#
#  The first configure (Xcode generator) takes about 10 seconds, SDL's
#  configure checks being preseeded (platform/ios/sdl_preseed.cmake); later
#  runs only rebuild what changed. The game is copied into <App>.app/game/ by
#  a post-build step, so editing a .fh file and re-running is enough.
#  Screenshot of the running app:
#      xcrun simctl io <UDID> screenshot out.png
#  See docs/IOS_PORT.md.
# ============================================================================
set -euo pipefail

here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)

game="$here/demo"
name="CLove"
display_name=""
bundle_id="org.clove.app"
icon=""
icon_background="000000"
launch_color="000000"
version="1.0"
build_number="1"
sdk="iphonesimulator"
three_d="OFF"
files="OFF"
photos_text=""
orientation=""
team=""
build_dir=""
config="Release"
device=""
run=1
console=0
envs=()
cmake_args=()

abspath() { (cd "$(dirname "$1")" && printf '%s/%s\n' "$(pwd)" "$(basename "$1")"); }

while [ $# -gt 0 ]; do
	case "$1" in
		--game)            game=$(cd "$2" && pwd); shift 2 ;;
		--name)            name=$2; shift 2 ;;
		--display-name)    display_name=$2; shift 2 ;;
		--bundle-id)       bundle_id=$2; shift 2 ;;
		--icon)            [ -f "$2" ] || { echo "build_ios.sh: no icon file '$2'" >&2; exit 2; }
		                   icon=$(abspath "$2"); shift 2 ;;
		--icon-background) icon_background=$2; shift 2 ;;
		--launch-color)    launch_color=$2; shift 2 ;;
		--version)         version=$2; shift 2 ;;
		--build-number)    build_number=$2; shift 2 ;;
		--3d)              three_d="ON"; shift ;;
		--files)           files="ON"; shift ;;
		--photos-text)     photos_text=$2; shift 2 ;;
		--orientation)     orientation=$2; shift 2 ;;
		--sdk)             sdk=$2; shift 2 ;;
		--team)            team=$2; shift 2 ;;
		--build-dir)       build_dir=$2; shift 2 ;;
		--config)          config=$2; shift 2 ;;
		--device)          device=$2; shift 2 ;;
		--no-run)          run=0; shift ;;
		--console)         console=1; shift ;;
		--cmake)           cmake_args+=("$2"); shift 2 ;;
		*=*)               envs+=("SIMCTL_CHILD_$1"); shift ;;
		-h|--help)         sed -n '3,59p' "$0" | sed 's/^#//'; exit 0 ;;
		*)                 echo "build_ios.sh: unknown argument '$1'" >&2; exit 2 ;;
	esac
done

case "$sdk" in
	iphonesimulator) [ -n "$build_dir" ] || build_dir="$root/build-ios-sim" ;;
	iphoneos)        [ -n "$build_dir" ] || build_dir="$root/build-ios-device" ;;
	*) echo "build_ios.sh: --sdk is iphonesimulator or iphoneos, not '$sdk'" >&2; exit 2 ;;
esac
case "$name" in
	*[!A-Za-z0-9._-]*|"") echo "build_ios.sh: --name '$name' must be letters, digits, '.', '_' or '-'" \
	                           "(it names the executable); use --display-name for the home screen" >&2; exit 2 ;;
esac
[ -f "$game/main.fh" ] || { echo "build_ios.sh: no main.fh in $game" >&2; exit 2; }

# The game says it once, in config.fh; Info.plist has to say it too.
if [ -z "$orientation" ] && [ -f "$game/config.fh" ]; then
	orientation=$(sed -nE 's/^[[:space:]]*[A-Za-z_]+\.orientation[[:space:]]*=[[:space:]]*"([a-z]+)".*/\1/p' \
		"$game/config.fh" | tail -1)
fi
orientation=${orientation:-landscape}

# Configure every time: it is quick once the cache exists, and regenerating
# the Xcode project *before* building matters -- a build that regenerates it
# itself still runs with the old project (e.g. the old game directory).
mkdir -p "$build_dir"
echo "== configure ($build_dir, $sdk)"
cmake -S "$root" -B "$build_dir" -G Xcode \
	-DCMAKE_SYSTEM_NAME=iOS \
	-DCMAKE_OSX_SYSROOT="$sdk" \
	-DCMAKE_OSX_ARCHITECTURES=arm64 \
	-DCMAKE_OSX_DEPLOYMENT_TARGET=16.0 \
	-DSTATIC_LIB=OFF \
	-DCLOVE_3D="$three_d" \
	-DCLOVE_IOS_FILES="$files" \
	-DCLOVE_IOS_PHOTOS_TEXT="$photos_text" \
	-DCLOVE_IOS_ORIENTATION="$orientation" \
	-DCLOVE_IOS_GAME_DIR="$game" \
	-DCLOVE_IOS_APP_NAME="$name" \
	-DCLOVE_IOS_DISPLAY_NAME="$display_name" \
	-DCLOVE_IOS_BUNDLE_ID="$bundle_id" \
	-DCLOVE_IOS_ICON="$icon" \
	-DCLOVE_IOS_ICON_BACKGROUND="$icon_background" \
	-DCLOVE_IOS_LAUNCH_COLOR="$launch_color" \
	-DCLOVE_IOS_VERSION="$version" \
	-DCLOVE_IOS_BUILD="$build_number" \
	-DCLOVE_IOS_TEAM_ID="$team" \
	"${cmake_args[@]+"${cmake_args[@]}"}" > "$build_dir/configure.log" 2>&1 \
	|| { tail -30 "$build_dir/configure.log"; exit 1; }

# Unsigned unless a team is given. CODE_SIGNING_ALLOWED=NO on the command line
# as well as in the project, so nothing ever asks for an identity.
xcode_args=(-quiet -jobs "${JOBS:-$(sysctl -n hw.ncpu)}")
if [ -z "$team" ]; then
	xcode_args+=(CODE_SIGNING_ALLOWED=NO)
else
	xcode_args+=(-allowProvisioningUpdates)
fi

echo "== build ($config, $sdk, game: $game)"
if ! cmake --build "$build_dir" --config "$config" --target clove -- "${xcode_args[@]}" \
		> "$build_dir/build.log" 2>&1; then
	grep -E "error:|\*\* BUILD FAILED" "$build_dir/build.log" | head -40
	echo "build_ios.sh: build failed, see $build_dir/build.log" >&2
	exit 1
fi
app="$build_dir/$config-$sdk/$name.app"
[ -d "$app" ] || { echo "build_ios.sh: no app at $app" >&2; exit 1; }
echo "   $app (game: $(find "$app/game" -type f | wc -l | tr -d ' ') files, $(du -sh "$app/game" | cut -f1))"

# What App Store Connect would refuse: a missing privacy reason or purpose text.
# CLOVE_IOS_CHECK=0 skips it, for a test build that is never uploaded
# (CLOVE_TEST_INPUT, CLOVE_IOS_STORE_TEST).
[ "${CLOVE_IOS_CHECK:-1}" = 0 ] || python3 -B "$here/check_app.py" "$app"

# A device build stops here: installing on a phone needs signing (--team)
# and is done from Xcode or `xcrun devicectl`, not by this script.
[ "$sdk" = "iphonesimulator" ] || exit 0

# Pick the booted simulator only when about to launch: a plain build must not
# install into whatever simulator someone else happens to have booted.
if [ -z "$device" ]; then
	[ $run -eq 1 ] || exit 0
	booted=$(xcrun simctl list devices booted | grep -Eo '\(([0-9A-F-]{36})\)' | tr -d '()' || true)
	if [ "$(printf '%s\n' "$booted" | grep -c .)" = "1" ]; then
		device=$booted
	else
		echo "build_ios.sh: pass --device <UDID> (booted: ${booted:-none})" >&2
		exit 2
	fi
fi

# Boot only if needed (and say so: whoever boots a simulator shuts it down).
if ! xcrun simctl list devices booted | grep -q "$device"; then
	echo "== booting $device (shut it down with: xcrun simctl shutdown $device)"
	xcrun simctl boot "$device"
	xcrun simctl bootstatus "$device" -b > /dev/null
fi

echo "== install on $device"
xcrun simctl install "$device" "$app"
[ $run -eq 1 ] || exit 0

echo "== launch $bundle_id ${envs[*]:-}"
if [ $console -eq 1 ]; then
	exec env "${envs[@]+"${envs[@]}"}" xcrun simctl launch --console-pty --terminate-running-process "$device" "$bundle_id"
fi
env "${envs[@]+"${envs[@]}"}" xcrun simctl launch --terminate-running-process "$device" "$bundle_id"
