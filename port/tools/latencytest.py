#!/usr/bin/env python3
"""MIDI -> audio latency of the t30 Dexed kernel, measured on the device from
the UART reception of a DIN note-on to (a) the block in which the onset was
rendered and (b) the onset arriving back at the ADC through the loopback
cable. The 3 note-on bytes on the wire add 0.96 ms before reception.

  port/.venv/bin/python port/tools/latencytest.py [--runs 20]
"""
import argparse, socket, statistics, sys, time
import devkit
import mido


def ctl(host, cmd, timeout=3.0):
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.settimeout(timeout)
    s.sendto(cmd.encode(), (host, 5000))
    return s.recv(1024).decode()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--host", default=devkit.pi_host())
    ap.add_argument("--port", default="Scarlett")
    ap.add_argument("--runs", type=int, default=20)
    a = ap.parse_args()

    out = mido.open_output([n for n in mido.get_output_names() if a.port in n][0])
    ctl(a.host, "init")          # single sine operator, attack rate 99

    render, adc = [], []
    for _ in range(a.runs):
        ctl(a.host, "latencyarm")
        out.send(mido.Message("note_on", note=81, velocity=127))
        time.sleep(0.15)
        r = dict(kv.split("=") for kv in ctl(a.host, "latency").split())
        out.send(mido.Message("note_off", note=81))
        time.sleep(0.15)
        if int(r["render"]) >= 0:
            render.append(int(r["render"]) / 1000)
        if int(r["adc"]) >= 0:
            adc.append(int(r["adc"]) / 1000)

    def show(name, v):
        if not v:
            print("%-28s no onset detected" % name)
            return
        print("%-28s min %5.2f  mean %5.2f  max %5.2f ms  (n=%d)"
              % (name, min(v), statistics.mean(v), max(v), len(v)))

    show("UART rx -> rendered block", render)
    show("UART rx -> sound at the ADC", adc)
    ok = len(adc) == a.runs and max(adc) < 10.0
    print("PASS" if ok else "FAIL")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
