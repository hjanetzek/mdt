#!/bin/sh
# Make a FAT32 disk image with the MicroDexed-touch SD card content
# (MicroDexed-touch/addon/SD), for the Linux host build (host/build/mdt --sd).
#   mksdimage.sh [--resample] [--rate N] [--resampler R] [IMAGE [SIZE_MB]]
#   default: host/sd.img, 2048 MB (sparse; MicroDexed-touch rejects cards
#   below 1 GB)
#   --resample     every WAV file at the engine's rate (sample_rate.h): MDT
#                  plays any WAV at that rate, off pitch at another;
#                  resampled in high quality where it isn't
#                  (tools/sdcontent.py; a few drum samples are 48 or 30 kHz).
#                  Without it the content is copied as it is.
#   --rate N       the same for a build at another rate (MDT_SAMPLE_RATE)
#   --resampler R  soxr (ffmpeg), sox or scipy (default: the first installed)
# Edit it with mtools, e.g. "mdir -i host/sd.img ::/", "mcopy -i host/sd.img FILE ::/DIR/".
set -e
PORT="$(dirname "$(readlink -f "$0")")/.."
CONTENT="$PORT/../MicroDexed-touch/addon/SD"
RESAMPLE=
while [ $# -gt 0 ]; do
	case "$1" in
	--resample)	RESAMPLE="${RESAMPLE:- }"; shift ;;
	--rate)		RESAMPLE="$RESAMPLE --rate $2"; shift 2 ;;
	--resampler)	RESAMPLE="$RESAMPLE --resampler $2"; shift 2 ;;
	*)		break ;;
	esac
done
IMAGE="${1:-$PORT/host/sd.img}"
SIZE="${2:-2048}"

if [ -n "$RESAMPLE" ]; then
	STAGE="$(mktemp -d)"
	trap 'rm -rf "$STAGE"' EXIT
	# shellcheck disable=SC2086
	python3 "$PORT/tools/sdcontent.py" $RESAMPLE "$STAGE/SD" | tail -1
	CONTENT="$STAGE/SD"
fi

rm -f "$IMAGE"
truncate -s "${SIZE}M" "$IMAGE"
mkfs.fat -F 32 -n MDT "$IMAGE" >/dev/null
mcopy -s -i "$IMAGE" "$CONTENT/"* ::/
echo "$IMAGE: $(mdir -i "$IMAGE" ::/ | tail -2 | head -1)"
