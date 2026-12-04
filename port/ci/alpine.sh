#!/bin/sh
# CI: Alpine / postmarketOS packages of the Linux build for one architecture
# (port/packaging/alpine/APKBUILD in an alpine:edge container: the nura
# devices run postmarketOS edge), signed with a throwaway key: install with
# `apk add --allow-untrusted`. The version gets the commit's date
# (pkgver_pYYYYMMDDHHMM), so testing builds are told apart from nura-builds'.
#   port/ci/alpine.sh ARCH [OUTDIR]     ARCH: aarch64, armv7, x86_64, ...;
#                                       default OUTDIR port/ci/out
# Needs Docker, git; the architecture natively or through binfmt/qemu.
set -e
PORT="$(cd "$(dirname "$(readlink -f "$0")")/.." && pwd)"
ARCH="$1"
OUT="$(mkdir -p "${2:-$PORT/ci/out}" && cd "${2:-$PORT/ci/out}" && pwd)"
case "$ARCH" in
aarch64) PLATFORM=linux/arm64 ;;
armv7) PLATFORM=linux/arm/v7 ;;
armhf) PLATFORM=linux/arm/v6 ;;
x86_64) PLATFORM=linux/amd64 ;;
x86) PLATFORM=linux/386 ;;
riscv64) PLATFORM=linux/riscv64 ;;
ppc64le) PLATFORM=linux/ppc64le ;;
*) echo "unknown architecture: $ARCH" >&2; exit 1 ;;
esac
HERE="$PORT/packaging/alpine"
VERSION="$(sed -n 's/^pkgver=//p' "$HERE/APKBUILD")_p$(git -C "$PORT" log -1 --format=%cd --date=format:%Y%m%d%H%M)"
STAGE="$PORT/ci/build/alpine-$ARCH"
rm -rf "$STAGE"
mkdir -p "$STAGE"
"$HERE/mktarball.sh" "$VERSION" "$STAGE" >/dev/null
cp "$HERE/microdexed-touch.post-install" "$STAGE/"
# the version, the tarball's checksum: abuild checksum in the container
sed -e "s/^pkgver=.*/pkgver=$VERSION/" -e '/^sha512sums=/,/^"/d' "$HERE/APKBUILD" > "$STAGE/APKBUILD"
docker run --rm --platform "$PLATFORM" -v "$STAGE:/pkg" -w /pkg alpine:edge sh -c '
	set -e
	apk add -q alpine-sdk >/dev/null
	# nura-builds CPU baseline (its scripts/abuild-cpu.conf): armv7 with NEON,
	# VFPv4 (Cortex-A7 and newer); Alpine'"'"'s own armv7 baseline has no NEON
	if [ "$(apk --print-arch)" = armv7 ]; then
		echo '"'"'export CFLAGS="$CFLAGS -mfpu=neon-vfpv4 -mtune=cortex-a7" CXXFLAGS="$CXXFLAGS -mfpu=neon-vfpv4 -mtune=cortex-a7"'"'"' >> /etc/abuild.conf
	fi
	abuild-keygen -a -n -q >/dev/null 2>&1
	abuild -F checksum
	# (its index step fails with the throwaway key: "Failed to create index", harmless)
	abuild -F -r -P /pkg/out || true
	chown -R '"$(id -u):$(id -g)"' /pkg' > "$STAGE/build.log" 2>&1 || true
if [ -z "$(find "$STAGE/out" -name "microdexed-touch-$VERSION-*.apk" 2>/dev/null)" ]; then
	tail -40 "$STAGE/build.log" >&2
	echo "no package built: $STAGE/build.log" >&2
	exit 1
fi
# the architecture in the file name (Alpine's are the same for every one)
for f in $(find "$STAGE/out" -name '*.apk'); do
	n="$(basename "$f" .apk)"
	cp "$f" "$OUT/$n-$ARCH.apk"
done
ls -l "$OUT"/*"$VERSION"*-"$ARCH".apk
