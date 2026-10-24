#!/bin/sh
# Start the netboot server as a transient systemd unit (run with sudo).
# Logs: journalctl -u mdt-netboot -f      Stop: systemctl stop mdt-netboot
exec systemd-run --unit=mdt-netboot --collect \
  dnsmasq -k -C "$(dirname "$(readlink -f "$0")")/dnsmasq.conf"
