#!/bin/sh
# Install the Circle boot files and a kernel on the Pi's SD card, for
# standalone booting (see tools/bootmode.sh).
#   sd-install.sh [--all] [kernel.img]              over the network, to the
#                                                   running MDT kernel
#                                                   (cmdline: sdupdate=1)
#   sd-install.sh --mount DIR [--all] [kernel.img]  to a card mounted on this host
# The boot files and cmdline.txt/config.txt come from the netboot directory;
# the kernel defaults to app/mdt/kernel8-rpi4.img. Only files that changed
# since the last install are copied (over the network: the checksums in
# NETBOOT_DIR/.sd-installed; mounted: compared with the card); --all copies
# everything. Over the network, files are uploaded as NAME.new by TFTP and
# renamed when all have arrived, so an interrupted install leaves the
# previous files in place.
set -e
. "$(dirname "$(readlink -f "$0")")/devkit.sh"
devkit_need PI_SERIAL
BOOT="$PORT/netboot/tftp/$PI_SERIAL"
[ -d "$BOOT" ] || BOOT="$BOOT.sd"			# boot mode sd (bootmode.sh)
HOST="$PI_HOST"
FILES="start4.elf fixup4.dat bcm2711-rpi-4-b.dtb armstub8-rpi4.bin config.txt cmdline.txt"
MANIFEST="$BOOT/.sd-installed"

MOUNT=
ALL=
while [ $# -gt 0 ]; do
	case "$1" in
	--mount) MOUNT="$2"; shift 2 ;;
	--all) ALL=1; shift ;;
	*) break ;;
	esac
done
KERNEL="${1:-$PORT/app/mdt/kernel8-rpi4.img}"
[ -f "$KERNEL" ] || { echo "no kernel: $KERNEL" >&2; exit 1; }

# source file of a card file
source_of() {
	if [ "$1" = kernel8-rpi4.img ]; then echo "$KERNEL"; else echo "$BOOT/$1"; fi
}

if [ -n "$MOUNT" ]; then
	n=0
	for f in $FILES kernel8-rpi4.img; do
		src="$(source_of "$f")"
		if [ -z "$ALL" ] && cmp -s "$src" "$MOUNT/$f"; then
			continue
		fi
		cp "$src" "$MOUNT/$f"
		echo "  $f ($(stat -c %s "$src") bytes)"
		n=$((n + 1))
	done
	sync
	echo "installed to $MOUNT ($n files changed)"
	exit 0
fi

devkit_need PI_HOST
[ -z "$ALL" ] || rm -f "$MANIFEST"
CHANGED=
for f in $FILES kernel8-rpi4.img; do
	sum="$(sha256sum < "$(source_of "$f")" | cut -d' ' -f1)"
	grep -qx "$sum  $f" "$MANIFEST" 2>/dev/null || CHANGED="$CHANGED $f"
done
if [ -z "$CHANGED" ]; then
	echo "the SD card on $HOST is up to date (--all copies anyway)"
	exit 0
fi

upload() {
	# a stuck transfer fails instead of hanging (reboot the Pi then)
	if ! curl -sS --fail --max-time 120 -T "$1" "tftp://$HOST/$2.new"; then
		echo "upload of $2 failed; if it keeps failing, reboot the Pi (its TFTP server may hang)" >&2
		exit 1
	fi
	echo "  $2 ($(stat -c %s "$1") bytes)"
}
for f in $CHANGED; do
	upload "$(source_of "$f")" "$f"
done
for f in $CHANGED; do
	reply=$("$PORT/tools/mdtctl.py" --host "$HOST" sdmv "$f.new" "$f")
	[ "$reply" = ok ] || { echo "sdmv $f: $reply" >&2; exit 1; }
done

# what is on the card now
for f in $FILES kernel8-rpi4.img; do
	echo "$(sha256sum < "$(source_of "$f")" | cut -d' ' -f1)  $f"
done > "$MANIFEST"
echo "installed to the SD card on $HOST:$CHANGED"
