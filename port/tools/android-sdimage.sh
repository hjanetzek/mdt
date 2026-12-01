#!/bin/sh
#
# android-sdimage.sh - the SD card image for the Android APK (assets/sd.img):
# the image of tools/mksdimage.sh (2 GB, sparse) without its empty end; the
# app restores the full size on its first start (android/main.cpp). The
# content at the build's sample rate (RATE, default the ports' rate,
# sample-rate.mk, or $MDT_SAMPLE_RATE). Only rebuilt when the SD content or
# the rate changed. Used by tools/android-build.sh and the Gradle build
# (android/build.gradle.kts).
#
#   tools/android-sdimage.sh OUTPUT [RATE]
#
set -e
PORT="$(cd "$(dirname "$0")/.." && pwd)"
OUTPUT="$1"
RATE="${2:-${MDT_SAMPLE_RATE:-$(sed -n 's/^PORT_SAMPLE_RATE *= *//p' "$PORT/sample-rate.mk")}}"
SD="$PORT/../MicroDexed-touch/addon/SD"
[ -n "$OUTPUT" ] || { echo "usage: $0 OUTPUT [RATE]" >&2; exit 1; }
# the image's rate, beside the assets directory (not packaged)
STAMP="$(dirname "$OUTPUT")/../.$(basename "$OUTPUT").rate"

if [ -f "$OUTPUT" ] && [ "$(cat "$STAMP" 2>/dev/null)" = "$RATE" ] &&
   [ -z "$(find "$SD" "$PORT/tools/sdcontent.py" -newer "$OUTPUT" | head -1)" ]; then
	exit 0
fi

mkdir -p "$(dirname "$OUTPUT")"
"$PORT/tools/mksdimage.sh" --rate "$RATE" "$OUTPUT.full" 2048 >/dev/null
python3 - "$OUTPUT.full" <<'PY'
import os, sys
# the end of the last data extent of the sparse file, in whole MB
fd = os.open(sys.argv[1], os.O_RDWR)
size = os.fstat(fd).st_size
end, pos = 0, 0
while pos < size:
    try:
        data = os.lseek(fd, pos, os.SEEK_DATA)
    except OSError:
        break
    pos = os.lseek(fd, data, os.SEEK_HOLE)
    end = pos
os.ftruncate(fd, (end + (1 << 20) - 1) >> 20 << 20)
os.close(fd)
PY
mv "$OUTPUT.full" "$OUTPUT"
echo "$RATE" > "$STAMP"
echo "$OUTPUT ($RATE Hz)"
