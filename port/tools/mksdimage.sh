#!/bin/sh
# Make a FAT32 disk image with the MicroDexed-touch SD card content
# (MicroDexed-touch/addon/SD), for the Linux host build (host/build/mdt --sd).
#   mksdimage.sh [IMAGE [SIZE_MB]]       default: host/sd.img, 2048 MB (sparse;
# MicroDexed-touch rejects cards below 1 GB)
# Edit it with mtools, e.g. "mdir -i host/sd.img ::/", "mcopy -i host/sd.img FILE ::/DIR/".
set -e
PORT="$(dirname "$(readlink -f "$0")")/.."
IMAGE="${1:-$PORT/host/sd.img}"
SIZE="${2:-2048}"
rm -f "$IMAGE"
truncate -s "${SIZE}M" "$IMAGE"
mkfs.fat -F 32 -n MDT "$IMAGE" >/dev/null
mcopy -s -i "$IMAGE" "$PORT/../MicroDexed-touch/addon/SD/"* ::/
echo "$IMAGE: $(mdir -i "$IMAGE" ::/ | tail -2 | head -1)"
