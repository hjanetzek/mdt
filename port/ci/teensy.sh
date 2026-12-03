#!/bin/sh
# CI: Teensy 4.1 firmware of MicroDexed-touch (PlatformIO environments of
# MicroDexed-touch/platformio.ini) to OUTDIR, as named by its copy_hex.py.
#   port/ci/teensy.sh [-o OUTDIR] [ENV ...]   default: port/ci/out, all environments
set -e
PORT="$(cd "$(dirname "$(readlink -f "$0")")/.." && pwd)"
MDT="$PORT/../MicroDexed-touch"
OUT="$PORT/ci/out"
if [ "$1" = "-o" ]; then OUT="$2"; shift 2; fi
mkdir -p "$OUT"
[ $# -gt 0 ] || set -- $(sed -n 's/^\[env:\(.*\)\]$/\1/p' "$MDT/platformio.ini")
rm -rf "$MDT/release"
for ENV in "$@"; do
	echo "== $ENV"
	pio run -d "$MDT" -e "$ENV"
done
find "$MDT/release" -name '*.hex' -exec cp {} "$OUT/" \;
ls -l "$OUT"/*.hex
