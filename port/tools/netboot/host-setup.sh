#!/bin/sh
# One-time host setup (run with sudo): open the firewall for the Pi.
set -e
PORT="$(cd "$(dirname "$(readlink -f "$0")")/../.." && pwd)"
. "$PORT/tools/devkit.sh"
devkit_need NET_INTERFACE PI_HOST
ufw allow in on "$NET_INTERFACE" to any port 67 proto udp comment 'mdt netboot dhcp'
ufw allow in on "$NET_INTERFACE" to any port 4011 proto udp comment 'mdt netboot pxe'
ufw allow from "$PI_HOST" comment 'mdt zynthian pi'
