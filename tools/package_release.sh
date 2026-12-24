#!/bin/sh
# Pack a built CLove for a release: the program, its licence and the licences
# of everything linked into it.
#
#   sh tools/package_release.sh <clove-binary> <name> [output-dir]
#
# Makes <output-dir>/<name>.zip for a clove.exe and <name>.tar.gz for the rest,
# with one folder, <name>, inside. release.yml runs it on every platform.
set -eu

here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/.." && pwd)
bin=${1:?usage: tools/package_release.sh <clove-binary> <name> [output-dir]}
name=${2:?usage: tools/package_release.sh <clove-binary> <name> [output-dir]}
out=${3:-$root/build/release}

mkdir -p "$out"
out=$(cd "$out" && pwd)
rm -rf "${out:?}/$name"
mkdir "$out/$name"
cp "$bin" "$out/$name/"
cp "$root/LICENSE.md" "$root/CHANGELOG.md" "$out/$name/"
cp -R "$root/licenses" "$out/$name/licenses"

cd "$out"
case "$bin" in
*.exe) rm -f "$name.zip" && zip -qrX "$name.zip" "$name" ;;
*) COPYFILE_DISABLE=1 tar -czf "$name.tar.gz" "$name" ;;
esac
rm -rf "${out:?}/$name"
ls -l "$out"
