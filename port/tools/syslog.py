#!/usr/bin/env python3
"""Receive Circle syslog (UDP 5514) from the Pi, print with host timestamp, append to a log file."""
import socket, sys, time

LOG = sys.argv[1] if len(sys.argv) > 1 else "pi.log"
s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
s.bind(("0.0.0.0", 5514))
with open(LOG, "a", buffering=1) as f:
    while True:
        data, addr = s.recvfrom(4096)
        line = "%s %s %s" % (time.strftime("%H:%M:%S"), addr[0], data.decode(errors="replace").rstrip())
        print(line, flush=True)
        f.write(line + "\n")
