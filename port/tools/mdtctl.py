#!/usr/bin/env python3
"""Send a command to the devkit UDP control port on the Pi and print the reply."""
import argparse, socket, sys
import devkit

ap = argparse.ArgumentParser()
ap.add_argument("command", nargs="+")
ap.add_argument("--host", default=devkit.pi_host())
ap.add_argument("--port", type=int, default=5000)
ap.add_argument("--timeout", type=float, default=3.0)
a = ap.parse_args()

s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
s.settimeout(a.timeout)
s.sendto(" ".join(a.command).encode(), (a.host, a.port))
try:
    data, _ = s.recvfrom(65536)
    print(data.decode(errors="replace"))
except socket.timeout:
    print("no reply", file=sys.stderr)
    sys.exit(1)
