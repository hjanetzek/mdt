#!/bin/sh
# One-time host setup (run with sudo): open the firewall for the Pi.
set -e
ufw allow in on enp67s0 to any port 67 proto udp comment 'mdt netboot dhcp'
ufw allow in on enp67s0 to any port 4011 proto udp comment 'mdt netboot pxe'
ufw allow from 192.168.178.91 comment 'mdt zynthian pi'
