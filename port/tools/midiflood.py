#!/usr/bin/env python3
"""DIN MIDI integrity test: send N control changes at full MIDI bandwidth via the
Scarlett and check that the Pi counted every byte (optionally while flooding the
network to provoke IRQ latency on core 0).

  port/.venv/bin/python port/tools/midiflood.py [--count 3000] [--netflood]
"""
import argparse, socket, sys, threading, time
import devkit
import mido


def ctl(host, cmd, timeout=3.0):
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.settimeout(timeout)
    s.sendto(cmd.encode(), (host, 5000))
    return s.recv(1024).decode()


def midistats(host):
    return dict(kv.split("=", 1) for kv in ctl(host, "midistats").split() if "=" in kv)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--host", default=devkit.pi_host())
    ap.add_argument("--port", default="Scarlett")
    ap.add_argument("--count", type=int, default=3000)
    ap.add_argument("--netflood", action="store_true")
    a = ap.parse_args()

    out = mido.open_output([n for n in mido.get_output_names() if a.port in n][0])

    stop = threading.Event()
    pongs = [0]

    def flood():
        s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        s.settimeout(0.2)
        while not stop.is_set():
            s.sendto(b"ping", (a.host, 5000))
            try:
                s.recv(64)
                pongs[0] += 1
            except socket.timeout:
                pass

    before = midistats(a.host)
    if a.netflood:
        t = threading.Thread(target=flood)
        t.start()

    # CC 2 (breath) with changing values: 3 bytes each, no running status from mido
    # paced in chunks at 90 % of the wire rate: the host side (rtmidi -> ALSA
    # -> USB MIDI) drops events when its queue overflows
    for i in range(a.count):
        out.send(mido.Message("control_change", control=2, value=i % 128))
        if i % 64 == 63:
            time.sleep(64 * 3 / 3125.0 / 0.9)
    nbytes = 3 * a.count
    time.sleep(nbytes / 3125.0 + 1.0)       # 31250 baud = 3125 bytes/s

    stop.set()
    after = midistats(a.host)
    got_bytes = int(after["bytes"]) - int(before["bytes"])
    got_msgs = int(after["messages"]) - int(before["messages"])
    print("sent %d messages / %d bytes, received %d messages / %d bytes%s"
          % (a.count, nbytes, got_msgs, got_bytes,
             ", %d pongs during the test" % pongs[0] if a.netflood else ""))
    ok = got_msgs == a.count
    print("PASS" if ok else "FAIL")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
