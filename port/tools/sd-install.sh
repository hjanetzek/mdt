#!/bin/sh
# Install the Circle boot files and a kernel on the Pi's SD card, for
# standalone booting (see tools/bootmode.sh).
#   sd-install.sh [kernel.img]                over the network, to the running
#                                             MDT kernel (cmdline: sdupdate=1)
#   sd-install.sh --mount DIR [kernel.img]    to a card mounted on this host
# The boot files and cmdline.txt/config.txt come from the netboot directory;
# the kernel defaults to app/mdt/kernel8-rpi4.img. Over the network, files
# are uploaded as NAME.new by TFTP and renamed when all have arrived, so an
# interrupted install leaves the previous files in place.
set -e
. "$(dirname "$(readlink -f "$0")")/devkit.sh"
devkit_need PI_SERIAL
BOOT="$PORT/netboot/tftp/$PI_SERIAL"
HOST="$PI_HOST"
FILES="start4.elf fixup4.dat bcm2711-rpi-4-b.dtb armstub8-rpi4.bin config.txt cmdline.txt"

MOUNT=
if [ "$1" = "--mount" ]; then
	MOUNT="$2"
	shift 2
fi
KERNEL="${1:-$PORT/app/mdt/kernel8-rpi4.img}"
[ -f "$KERNEL" ] || { echo "no kernel: $KERNEL" >&2; exit 1; }

if [ -n "$MOUNT" ]; then
	for f in $FILES; do
		cp "$BOOT/$f" "$MOUNT/$f"
	done
	cp "$KERNEL" "$MOUNT/kernel8-rpi4.img"
	sync
	echo "installed to $MOUNT"
	exit 0
fi

devkit_need PI_HOST
upload() {
	curl -sS --fail -T "$1" "tftp://$HOST/$2.new"
	echo "  $2 ($(stat -c %s "$1") bytes)"
}
for f in $FILES; do
	upload "$BOOT/$f" "$f"
done
upload "$KERNEL" kernel8-rpi4.img
for f in $FILES kernel8-rpi4.img; do
	reply=$("$PORT/tools/mdtctl.py" sdmv "$f.new" "$f")
	[ "$reply" = ok ] || { echo "sdmv $f: $reply" >&2; exit 1; }
done
echo "installed to the SD card on $HOST"
