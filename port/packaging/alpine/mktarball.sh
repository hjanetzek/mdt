#!/bin/sh
# The source tarball of the Linux build for the Alpine / nura package
# (APKBUILD next to this script), until the sources are published: of a
# parent commit (HEAD, or MKTARBALL_REV), the port/ parts the desktop build
# needs, and at the commits it records MicroDexed-touch (sources,
# third-party, the SD card content), teensy-audio, arduino_midi_library and
# Circle's FatFs. Local release for the builder VM: release.sh.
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

# every repo at the commit the parent commit records (not the submodules'
# checkouts, which may be on other branches)
REV="${MKTARBALL_REV:-HEAD}"
commit_of() {
	git -C "$TOP" rev-parse "$REV:$1"
}
P=$(git -C "$TOP" rev-parse "$REV")
MDT=$(commit_of MicroDexed-touch)
CIRCLE=$(git -C "$TOP/circle-stdlib" rev-parse "$(commit_of circle-stdlib):libs/circle")

# repo, commit, prefix inside the tarball, paths
archive() {
	git -C "$TOP/$1" archive --format=tar --prefix="$NAME/$3" "$2" -- $4 | tar -x -C "$TMP"
}
archive . "$P" "" "port/host port/app/mdt port/addon port/hal/zynthian_v4 port/cmake \
	port/sample-rate.mk port/tools/ino2cpp.py port/tools/mksdimage.sh port/tools/sdcontent.py \
	port/packaging/alpine/microdexed-touch.sh port/packaging/alpine/90-microdexed-touch.rules"
archive MicroDexed-touch "$MDT" MicroDexed-touch/ "MicroDexed-touch third-party addon/SD"
archive teensy-audio "$(commit_of teensy-audio)" teensy-audio/ "."
archive arduino_midi_library "$(commit_of arduino_midi_library)" arduino_midi_library/ "src"
archive circle-stdlib/libs/circle "$CIRCLE" circle-stdlib/libs/circle/ "addon/fatfs"

tar -C "$TMP" --owner=0 --group=0 --numeric-owner --sort=name \
	--mtime="@$(git -C "$TOP/MicroDexed-touch" log -1 --format=%ct "$MDT")" \
	-czf "$OUT/$NAME.tar.gz" "$NAME"
cd "$OUT"
sha512sum "$NAME.tar.gz"
