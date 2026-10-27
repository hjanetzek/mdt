#!/bin/sh
# Deploy a Circle kernel to the netboot dir and reboot the Pi into it.
#   deploy.sh path/to/kernel8-rpi4.img
# If the running kernel has no control port (or is hung), the watchdog or a
# power cycle will pick up the new image on the next boot.
set -e
. "$(dirname "$(readlink -f "$0")")/devkit.sh"
devkit_need PI_SERIAL
TFTP="$PORT/netboot/tftp/$PI_SERIAL"
[ -d "$TFTP" ] || { echo "boot mode is sd (tools/bootmode.sh net, or tools/sd-install.sh)" >&2; exit 1; }
cp "$1" "$TFTP/kernel8-rpi4.img"
echo "deployed $(stat -c %s "$1") bytes"
"$(dirname "$(readlink -f "$0")")/mdtctl.py" reboot --timeout 1 || true
