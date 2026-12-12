#!/bin/sh
# Make a FAT32 disk image with the MicroDexed-touch SD card content
# (MicroDexed-touch/addon/SD): a card for the Pi (dd it to an SD card, or
# copy its files) or another FAT device. The Linux build's card is a
# directory instead (mdt --sd DIR: tools/sdcontent.py DIR), Android's image
# comes from tools/android-sdimage.sh.
#   mksdimage.sh [--rate N] [--resampler R] [--as-is] [IMAGE [SIZE_MB]]
#   default: sd.img, 2048 MB (sparse; MicroDexed-touch rejects cards
#   below 1 GB)
#   Every WAV file is at the build's rate: MDT plays any WAV at its rate,
#   off pitch at another; resampled in high quality where it isn't
#   (tools/sdcontent.py; addon/SD is 44.1 kHz content, a few drum samples
#   48 or 30 kHz).
#   --rate N       the build's MDT_SAMPLE_RATE (default: the ports' rate,
#                  sample-rate.mk: 48000; -DMDT_SAMPLE_RATE=44100: 44100)
#   --resampler R  soxr (ffmpeg), sox or scipy (default: the first installed)
#   --as-is        the content as it is, not resampled
#   (--resample: the default, accepted as before)
# Edit it with mtools, e.g. "mdir -i sd.img ::/", "mcopy -i sd.img FILE ::/DIR/".
set -e
PORT="$(dirname "$(readlink -f "$0")")/.."
CONTENT="$PORT/../MicroDexed-touch/addon/SD"
RESAMPLE=" "
while [ $# -gt 0 ]; do
	case "$1" in
	--resample)	shift ;;
	--as-is)	RESAMPLE=; shift ;;
	--rate)		RESAMPLE="$RESAMPLE --rate $2"; shift 2 ;;
	--resampler)	RESAMPLE="$RESAMPLE --resampler $2"; shift 2 ;;
	*)		break ;;
	esac
done
IMAGE="${1:-sd.img}"
SIZE="${2:-2048}"

if [ -n "$RESAMPLE" ]; then
	STAGE="$(mktemp -d)"
	trap 'rm -rf "$STAGE"' EXIT
	# shellcheck disable=SC2086
	python3 "$PORT/tools/sdcontent.py" $RESAMPLE "$STAGE/SD" > "$STAGE/log" || { cat "$STAGE/log" >&2; exit 1; }
	tail -1 "$STAGE/log"
	CONTENT="$STAGE/SD"
fi

rm -f "$IMAGE"
truncate -s "${SIZE}M" "$IMAGE"
mkfs.fat -F 32 -n MDT "$IMAGE" >/dev/null
mcopy -s -i "$IMAGE" "$CONTENT/"* ::/
echo "$IMAGE: $(mdir -i "$IMAGE" ::/ | tail -2 | head -1)"
