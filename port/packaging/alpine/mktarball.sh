#!/bin/sh
# The source tarball of the Linux build for the Alpine / nura package
# (APKBUILD next to this script), until the sources are published: the
# committed state (HEAD) of the parent repo's port/ parts the desktop build
# needs, MicroDexed-touch (sources, third-party, the SD card content),
# teensy-audio, arduino_midi_library and Circle's FatFs.
#   mktarball.sh [VERSION] [OUTDIR]   default: the APKBUILD's pkgver, this directory
# Prints the sha512 line for the APKBUILD.
set -e
HERE="$(dirname "$(readlink -f "$0")")"
TOP="$HERE/../../.."
VERSION="${1:-$(sed -n 's/^pkgver=//p' "$HERE/APKBUILD")}"
OUT="${2:-$HERE}"
NAME="microdexed-touch-$VERSION"
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT

# repo, prefix inside the tarball, paths
archive() {
	git -C "$TOP/$1" archive --format=tar --prefix="$NAME/$2" HEAD -- $3 | tar -x -C "$TMP"
}
archive . "" "port/host port/app/mdt port/addon port/hal/zynthian_v4 port/cmake \
	port/tools/ino2cpp.py port/tools/mksdimage.sh \
	port/packaging/alpine/microdexed-touch.sh port/packaging/alpine/90-microdexed-touch.rules"
archive MicroDexed-touch MicroDexed-touch/ "MicroDexed-touch third-party addon/SD"
archive teensy-audio teensy-audio/ "."
archive arduino_midi_library arduino_midi_library/ "src"
archive circle-stdlib/libs/circle circle-stdlib/libs/circle/ "addon/fatfs"

tar -C "$TMP" --owner=0 --group=0 --numeric-owner --sort=name \
	--mtime="@$(git -C "$TOP/MicroDexed-touch" log -1 --format=%ct)" \
	-czf "$OUT/$NAME.tar.gz" "$NAME"
cd "$OUT"
sha512sum "$NAME.tar.gz"
