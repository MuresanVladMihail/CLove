#!/bin/sh
# ============================================================================
#  platform/ios/bundle_game.sh <game dir> <dest>  --  copy a CLove game into
#  the app bundle (<App>.app/game). Run by the clove target's post-build step
#  (platform/ios/ios.cmake) after every build.
#
#  Mirrors the game: files deleted from the game, or newly ignored, leave the
#  bundle too. Never copied: version-control metadata, .DS_Store, and the
#  .cloveignore file itself. A game keeps anything else out (screenshots,
#  desktop builds, tools, desktop saves) with a .cloveignore in its root:
#  rsync exclude patterns, one per line, '#' comments; a leading '/' anchors
#  a pattern to the game's root and a trailing '/' matches directories only:
#
#      /dist/          the desktop builds
#      /shots/         screenshots
#      *.psd           source art, anywhere
#
#  Read at build time, so editing .cloveignore takes effect on the next build.
#  Everything that is left is what the phone gets: on a device the bundle is
#  read-only, so saves go to love.filesystem.getSaveDirectory(), never here.
# ============================================================================
set -eu

game=${1:?usage: bundle_game.sh <game dir> <dest>}
dest=${2:?usage: bundle_game.sh <game dir> <dest>}

if [ ! -f "$game/main.fh" ]; then
	echo "bundle_game.sh: error: no main.fh in $game" >&2
	exit 1
fi

set -- --exclude=.git --exclude=.gitignore --exclude=.gitattributes \
	--exclude=.gitmodules --exclude=.svn --exclude=.hg --exclude=.DS_Store \
	--exclude=.cloveignore
if [ -f "$game/.cloveignore" ]; then
	set -- "$@" "--exclude-from=$game/.cloveignore"
fi

mkdir -p "$dest"
# --delete-excluded: something the game ignores now is removed from a bundle
# that still has it from an earlier build. -i lists what changed.
# (A plain assignment, so that a failing rsync still stops the script.)
copied=$(rsync -ai --delete --delete-excluded "$@" "$game/" "$dest/")
changed=$(printf '%s' "$copied" | grep -c . || true)

# A signed build: Xcode signs the bundle once, and on a later build where
# only the game changed it does not sign it again, so the copy above would
# leave a seal that no longer matches ("a sealed resource is missing or
# invalid") and the phone refuses to launch the app. Sign it again here,
# with the identity and the entitlements it already has, whenever the copy
# changed something. Xcode's environment says whether the build signs.
bundle=$(dirname "$dest")
if [ "$changed" != 0 ] && [ "${CODE_SIGNING_ALLOWED:-NO}" = YES ] &&
	[ -n "${EXPANDED_CODE_SIGN_IDENTITY:-}" ] && [ -d "$bundle/_CodeSignature" ]; then
	codesign --force --sign "$EXPANDED_CODE_SIGN_IDENTITY" \
		--preserve-metadata=identifier,entitlements,flags --generate-entitlement-der \
		--timestamp=none "$bundle"
	echo "bundle_game.sh: $bundle signed again ($changed changes)"
fi

files=$(find "$dest" -type f | wc -l | tr -d ' ')
size=$(du -sh "$dest" | cut -f1)
echo "bundle_game.sh: $game -> $dest ($files files, $size)"
