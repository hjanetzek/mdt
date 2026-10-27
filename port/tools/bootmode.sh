#!/bin/sh
# Select how the Pi boots: from the netboot server or from its SD card.
#   bootmode.sh [net|sd] [--reboot]      without a mode: show the current one
# The EEPROM boot order is network, then SD (BOOT_ORDER=0xf12): "sd" hides
# the Pi's TFTP directory, so the network boot fails and the bootloader
# falls back to the card (install it first: tools/sd-install.sh). Without
# the host (netboot server down or unplugged) the Pi always boots from SD.
set -e
. "$(dirname "$(readlink -f "$0")")/devkit.sh"
devkit_need PI_SERIAL
TFTP="$PORT/netboot/tftp"
DIR="$PI_SERIAL"

if [ -d "$TFTP/$DIR" ]; then current=net; else current=sd; fi

case "$1" in
"")
	echo "$current"
	exit 0
	;;
net)
	[ "$current" = net ] || mv "$TFTP/$DIR.sd" "$TFTP/$DIR"
	;;
sd)
	[ "$current" = sd ] || mv "$TFTP/$DIR" "$TFTP/$DIR.sd"
	;;
*)
	echo "usage: $0 [net|sd] [--reboot]" >&2
	exit 1
	;;
esac
echo "boot mode: $1"

if [ "$2" = "--reboot" ]; then
	"$PORT/tools/mdtctl.py" reboot --timeout 1 || true
fi
