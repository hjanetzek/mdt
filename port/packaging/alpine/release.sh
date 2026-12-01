#!/bin/sh
# A local release of the Alpine / nura package, for nura-builds' builder VM
# (tools/vm-deploy.sh) until the sources are published: one directory with
# the source tarball of the committed state (mktarball.sh), the APKBUILD with
# the tarball's checksum, the install script and a BUILDINFO (commits,
# checksum). The directory stays put between releases: the builder VM can
# always take the recipe from there.
#   release.sh [-t] [OUTDIR]
#   OUTDIR  default $MDT_PKG_DIR or ~/bastel/pkg/microdexed-touch
#   -t      test: build the package in an alpine:3.22 Docker container
#           (x86_64) and install it in a fresh one
# The repo's APKBUILD gets the new checksum too (commit it).
set -e
HERE="$(dirname "$(readlink -f "$0")")"
TOP="$HERE/../../.."
TEST=
[ "$1" = "-t" ] && { TEST=1; shift; }
OUT="${1:-${MDT_PKG_DIR:-$HOME/bastel/pkg/microdexed-touch}}"
PKG=microdexed-touch
VERSION="$(sed -n 's/^pkgver=//p' "$HERE/APKBUILD")"
TARBALL="$PKG-$VERSION.tar.gz"

if [ -n "$(git -C "$TOP" status --porcelain -- port/host port/app/mdt port/addon port/hal/zynthian_v4 port/cmake port/sample-rate.mk port/tools/sdcontent.py port/packaging/alpine | grep -v APKBUILD)" ]; then
	echo "note: uncommitted changes in port/: the tarball has the committed state" >&2
fi

mkdir -p "$OUT"
SUM="$("$HERE/mktarball.sh" "$VERSION" "$OUT" | cut -d' ' -f1)"
sed -i "s/^\(SKIP\|[0-9a-f]\{128\}\)  $TARBALL/$SUM  $TARBALL/" "$HERE/APKBUILD"
cp "$HERE/APKBUILD" "$HERE/$PKG.post-install" "$OUT/"
{
	echo "package $PKG $VERSION-r$(sed -n 's/^pkgrel=//p' "$HERE/APKBUILD")"
	echo "parent $(git -C "$TOP" rev-parse HEAD)"
	echo "MicroDexed-touch $(git -C "$TOP" rev-parse HEAD:MicroDexed-touch)"
	echo "sha512 $SUM"
	echo "made $(date -Iseconds)"
} > "$OUT/BUILDINFO"
echo "$OUT: $TARBALL, APKBUILD, $PKG.post-install, BUILDINFO"
git -C "$TOP" diff --quiet -- port/packaging/alpine/APKBUILD || echo "the APKBUILD's checksum changed: commit it"

if [ -n "$TEST" ]; then
	# root-owned files of an interrupted test: back to the user first
	[ -d "$OUT/test" ] && docker run --rm -v "$OUT/test:/pkg" alpine:3.22 chown -R "$(id -u):$(id -g)" /pkg
	rm -rf "$OUT/test"
	mkdir -p "$OUT/test"
	cp "$OUT/$TARBALL" "$OUT/APKBUILD" "$OUT/$PKG.post-install" "$OUT/test/"
	docker run --rm -v "$OUT/test:/pkg" -w /pkg alpine:3.22 sh -c \
		'apk add -q alpine-sdk >/dev/null 2>&1 && abuild-keygen -a -n -q >/dev/null 2>&1 && abuild -F -r -P /pkg/out' \
		> "$OUT/test/build.log" 2>&1 || true	# "Failed to create index" at the end is harmless
	# the container ran as root: the files back to the user (else the next
	# release can't remove them)
	docker run --rm -v "$OUT/test:/pkg" alpine:3.22 chown -R "$(id -u):$(id -g)" /pkg
	APK="$(find "$OUT/test/out" -name "$PKG-[0-9]*.apk" 2>/dev/null | head -1)"	# not -dbg
	[ -n "$APK" ] || { echo "test build failed: $OUT/test/build.log" >&2; exit 1; }
	echo "test build: $APK"
	docker run --rm -v "$(dirname "$APK"):/apk:ro" alpine:3.22 sh -c \
		"apk add -q --allow-untrusted /apk/$(basename "$APK") >/dev/null && adduser -D u &&
		 su u -c 'timeout 20 $PKG --headless --audio-driver none --no-alsa --port 0 > /tmp/mdt.log 2>&1; test -f ~/.local/share/$PKG/sd.img' &&
		 grep -q 'loop()' /tmp/mdt.log" \
		&& echo "test install and start: ok" || { echo "test install or start failed" >&2; exit 1; }
fi
