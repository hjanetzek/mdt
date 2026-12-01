#!/usr/bin/env python3
"""Capture output + loopback input from the audio test kernel and analyze it.

Needs the line-out -> line-in loopback cable. Run with the venv:
  port/.venv/bin/python port/tools/audiotest.py [--frames 96000] [--save capture.npz]
MDT_SAMPLE_RATE=44100 for a kernel built at 44.1 kHz.
"""
import argparse, socket, struct, sys, time
import devkit
import numpy as np

FS = devkit.sample_rate()     # the kernel's rate (port/sample-rate.mk)
FULL = float(1 << 23)          # 24 bit full scale


def capture(host, frames, timeout=30.0):
    data = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    data.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 8 << 20)
    data.bind(("0.0.0.0", 5001))
    data.settimeout(1.0)

    ctl = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    ctl.settimeout(timeout)
    ctl.sendto(b"capture %d" % frames, (host, 5000))

    buf = None
    received = set()
    total = None
    deadline = time.time() + timeout
    reply = None
    while time.time() < deadline:
        try:
            pkt, _ = data.recvfrom(2048)
        except socket.timeout:
            if total is not None and len(received) * 88 >= total:
                break
            continue
        start, total = struct.unpack_from("<II", pkt)
        payload = np.frombuffer(pkt, dtype="<i4", offset=8).reshape(-1, 4)
        if buf is None:
            buf = np.zeros((total, 4), dtype=np.int32)
        buf[start:start + len(payload)] = payload
        received.add(start)
        if len(received) == (total + 87) // 88:
            break
    try:
        reply = ctl.recv(256).decode()
    except socket.timeout:
        pass
    if buf is None:
        sys.exit("no capture data received (reply: %s)" % reply)
    missing = (total + 87) // 88 - len(received)
    return buf, missing, reply


def analyze(x, name):
    """Frequency, level, THD+N and glitch count of a (supposedly) pure sine."""
    x = x.astype(np.float64) / FULL
    n = len(x)
    rms = np.sqrt(np.mean(x ** 2))
    if rms < 1e-6:
        return {"name": name, "silent": True}

    w = np.hanning(n)
    spec = np.abs(np.fft.rfft((x - x.mean()) * w))
    k = int(np.argmax(spec[1:])) + 1
    # parabolic interpolation of the peak
    a, b, c = np.log(spec[k - 1:k + 2] + 1e-30)
    p = 0.5 * (a - c) / (a - 2 * b + c)
    f0 = (k + p) * FS / n

    # THD+N in the frequency domain: everything except the carrier (and DC),
    # 4-term Blackman-Harris window (main lobe +-4 bins)
    bh = np.blackman(n) if n < 16 else (0.35875 - 0.48829 * np.cos(2 * np.pi * np.arange(n) / n)
                                        + 0.14128 * np.cos(4 * np.pi * np.arange(n) / n)
                                        - 0.01168 * np.cos(6 * np.pi * np.arange(n) / n))
    p = np.abs(np.fft.rfft((x - x.mean()) * bh)) ** 2
    kc = int(round(f0 * n / FS))
    carrier = p[max(kc - 5, 0):kc + 6].sum()
    rest = p[6:].sum() - carrier
    thdn_db = 10 * np.log10(max(rest, 1e-30) / carrier)
    amp = np.sqrt(4 * carrier / (n * np.sum(bh ** 2)))  # peak amplitude (Parseval, one-sided)

    # glitches: a pure sine satisfies x[n+1] + x[n-1] = 2 cos(w) x[n] exactly,
    # so the prediction error spikes at any discontinuity
    w = 2 * np.pi * f0 / FS
    e = x[2:] + x[:-2] - 2 * np.cos(w) * x[1:-1]
    noise = np.median(np.abs(e)) / 0.6745 + 1e-9    # robust sigma
    idx = np.nonzero(np.abs(e) > max(12 * noise, 2e-4))[0] + 1
    glitches = 0 if len(idx) == 0 else 1 + int(np.sum(np.diff(idx) > 32))

    return {"name": name, "silent": False, "freq": f0, "peak_dbfs": 20 * np.log10(amp),
            "thdn_db": thdn_db, "dc": x.mean(), "glitches": glitches,
            "first_glitch": int(idx[0]) if len(idx) else None}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--host", default=devkit.pi_host())
    ap.add_argument("--frames", type=int, default=2 * FS)
    ap.add_argument("--save")
    ap.add_argument("--max-thdn-in", type=float, default=-60.0, help="dB, loopback inputs")
    ap.add_argument("--max-thdn-out", type=float, default=-80.0, help="dB, digital outputs")
    a = ap.parse_args()

    buf, missing, reply = capture(a.host, a.frames)
    print("capture: %d frames, %d packets missing, device reply: %s" % (len(buf), missing, reply))
    if a.save:
        np.savez_compressed(a.save, data=buf)

    # skip the first block in case the loopback starts mid-capture
    buf = buf[256:]
    ok = missing == 0
    for col, name in enumerate(["out L", "out R", "in L", "in R"]):
        r = analyze(buf[:, col], name)
        if r["silent"]:
            print("%-6s silent" % name)
            ok = False
            continue
        print("%-6s %8.2f Hz  %6.2f dBFS  THD+N %6.1f dB  dc %+.4f  glitches %d%s"
              % (name, r["freq"], r["peak_dbfs"], r["thdn_db"], r["dc"], r["glitches"],
                 "" if r["first_glitch"] is None else " (first at %d)" % r["first_glitch"]))
        limit = a.max_thdn_out if name.startswith("out") else a.max_thdn_in
        if r["glitches"] or r["thdn_db"] > limit:
            ok = False
    print("PASS" if ok else "FAIL")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
