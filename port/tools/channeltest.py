#!/usr/bin/env python3
"""T3.2: play one note on each MIDI channel (DIN, via the Scarlett) and check
the rendered output of the Pi (capture of the output channels, no loopback
needed): level while held, fundamental, level after the release.

  port/.venv/bin/python port/tools/channeltest.py [--channels 1-16] [--note 60]
"""
import argparse, importlib.util, os, sys, threading, time
import devkit
import numpy as np
import mido

HERE = os.path.dirname(os.path.abspath(__file__))
spec = importlib.util.spec_from_file_location("audiotest", os.path.join(HERE, "audiotest.py"))
at = importlib.util.module_from_spec(spec)
spec.loader.exec_module(at)

RATE = devkit.sample_rate()   # the kernel's rate (port/sample-rate.mk)


def db(x):
    return 20 * np.log10(np.sqrt(np.mean(x * x)) + 1e-12)


def fundamental(x):
    """strongest low peak (harmonic product spectrum over 3 harmonics)"""
    w = np.hanning(len(x))
    sp = np.abs(np.fft.rfft(x * w))
    hps = sp.copy()
    for h in (2, 3):
        hps[: len(sp) // h] *= sp[::h][: len(sp) // h]
    lo = int(30 * len(x) / RATE)
    k = lo + np.argmax(hps[lo: len(sp) // 3])
    return k * RATE / len(x)


def parse_channels(s):
    out = []
    for part in s.split(","):
        a, _, b = part.partition("-")
        out += range(int(a), int(b or a) + 1)
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--host", default=devkit.pi_host())
    ap.add_argument("--port", default="Scarlett")
    ap.add_argument("--channels", default="1-16")
    ap.add_argument("--note", type=int, default=60)
    ap.add_argument("--hold", type=float, default=1.0)
    ap.add_argument("--release", type=float, default=2.0)
    a = ap.parse_args()

    out = mido.open_output([n for n in mido.get_output_names() if a.port in n][0])
    expect = 440.0 * 2 ** ((a.note - 69) / 12)
    print("note %d (%.1f Hz), hold %.1f s, release %.1f s" % (a.note, expect, a.hold, a.release))
    print("ch  silence   held   f0 (Hz)  ratio   after release")

    for ch in parse_channels(a.channels):
        def play():
            time.sleep(0.3)
            out.send(mido.Message("note_on", channel=ch - 1, note=a.note, velocity=100))
            time.sleep(a.hold)
            out.send(mido.Message("note_off", channel=ch - 1, note=a.note))

        frames = int((0.3 + a.hold + a.release) * RATE)
        t = threading.Thread(target=play)
        t.start()
        buf, missing, reply = at.capture(a.host, frames)
        t.join()

        x = buf[:, :2].astype(np.float64).mean(axis=1) / 2 ** 23
        quiet = x[: int(0.2 * RATE)]
        held = x[int(0.55 * RATE): int((0.3 + a.hold) * RATE)]
        tail = x[-int(0.3 * RATE):]
        lh = db(held)
        f0 = fundamental(held) if lh > -60 else 0.0
        print("%2d  %6.1f  %6.1f  %8.1f  %5.2f  %6.1f dBFS%s" % (
            ch, db(quiet), lh, f0, f0 / expect if f0 else 0, db(tail),
            "  (missing %d packets)" % missing if missing else ""), flush=True)
        time.sleep(0.3)


if __name__ == "__main__":
    sys.exit(main())
