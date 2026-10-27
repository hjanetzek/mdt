#!/bin/sh
# Start the netboot server as a transient systemd unit (run with sudo).
# Logs: journalctl -u mdt-netboot -f      Stop: systemctl stop mdt-netboot
# The dnsmasq configuration (netboot/dnsmasq.conf) is made from
# dnsmasq.conf.in and devkit.conf.
set -e
PORT="$(cd "$(dirname "$(readlink -f "$0")")/../.." && pwd)"
. "$PORT/tools/devkit.sh"
devkit_need NET_INTERFACE NET_RANGE PI_MAC
OWNER="${SUDO_USER:-$(id -un)}"
mkdir -p "$PORT/netboot/tftp"
sed -e "s|@NET_INTERFACE@|$NET_INTERFACE|" -e "s|@NET_RANGE@|$NET_RANGE|" \
    -e "s|@PI_MAC@|$PI_MAC|" -e "s|@TFTP_ROOT@|$PORT/netboot/tftp|" \
    -e "s|@USER@|$OWNER|" -e "s|@GROUP@|$(id -gn "$OWNER")|" \
    "$PORT/tools/netboot/dnsmasq.conf.in" > "$PORT/netboot/dnsmasq.conf"
exec systemd-run --unit=mdt-netboot --collect \
  dnsmasq -k -C "$PORT/netboot/dnsmasq.conf"
