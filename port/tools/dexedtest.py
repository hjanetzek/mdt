#!/usr/bin/env python3
"""M2 test: play Dexed on the Pi over DIN MIDI (Scarlett -> Zynthian MIDI IN)
and check pitch, release and load via the loopback capture.

  port/.venv/bin/python port/tools/dexedtest.py
"""
import argparse, importlib.util, os, socket, sys, time
import devkit
import mido
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
spec = importlib.util.spec_from_file_location("audiotest", os.path.join(HERE, "audiotest.py"))
at = importlib.util.module_from_spec(spec)
spec.loader.exec_module(at)


def ctl(host, cmd, timeout=10.0):
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.settimeout(timeout)
    s.sendto(cmd.encode(), (host, 5000))
    return s.recv(1024).decode()


def stats(host, cmd):
    return dict(kv.split("=", 1) for kv in ctl(host, cmd).split() if "=" in kv)


def note_freq(n):
    return 440.0 * 2 ** ((n - 69) / 12)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--host", default=devkit.pi_host())
    ap.add_argument("--port", default="Scarlett")
    a = ap.parse_args()

    out = mido.open_output([n for n in mido.get_output_names() if a.port in n][0])
    ok = True

    def check(cond, text):
        nonlocal ok
        print("%s %s" % ("ok  " if cond else "FAIL", text))
        ok = ok and cond

    # 1. pitch with the init voice (single sine operator)
    print(ctl(a.host, "init"))
    before = stats(a.host, "midistats")
    for n in (57, 69, 81):
        out.send(mido.Message("note_on", note=n, velocity=100))
        time.sleep(0.3)
        buf, missing, _ = at.capture(a.host, 22050)
        out.send(mido.Message("note_off", note=n))
        for col, name in ((0, "out"), (2, "in L")):
            r = at.analyze(buf[256:, col], name)
            if r["silent"]:
                check(False, "note %d %s silent" % (n, name))
                continue
            dev = abs(r["freq"] - note_freq(n))
            check(dev < 0.5, "note %d %-4s %7.2f Hz (expected %7.2f) %6.1f dBFS THD+N %5.1f dB"
                  % (n, name, r["freq"], note_freq(n), r["peak_dbfs"], r["thdn_db"]))
        time.sleep(0.5)
    after = stats(a.host, "midistats")
    check(int(after["noteson"]) - int(before["noteson"]) == 3, "MIDI note-ons received over DIN: %d"
          % (int(after["noteson"]) - int(before["noteson"])))
    check(int(after["notesoff"]) - int(before["notesoff"]) == 3, "MIDI note-offs received over DIN: %d"
          % (int(after["notesoff"]) - int(before["notesoff"])))

    # 2. release: silence after note off
    time.sleep(1.0)
    buf, _, _ = at.capture(a.host, 4410)
    peak = np.abs(buf[:, 0]).max() / at.FULL
    check(peak < 1e-3, "released: output peak %.2g" % peak)

    # 3. load: real voice, 16 note chord
    out.send(mido.Message("control_change", control=0, value=0))
    out.send(mido.Message("program_change", program=0))        # bank 0 voice 1
    time.sleep(0.3)
    ctl(a.host, "reset")
    ctl(a.host, "dexedstats")
    notes = list(range(48, 80, 2))
    for n in notes:
        out.send(mido.Message("note_on", note=n, velocity=110))
    time.sleep(1.0)
    st = stats(a.host, "stats")
    ds = stats(a.host, "dexedstats")
    ms = stats(a.host, "midistats")
    for n in notes:
        out.send(mido.Message("note_off", note=n))
    check(int(ms["playing"]) == 16, "16 note chord: %s voices playing" % ms["playing"])
    check(int(st["underruns"]) == 0, "underruns during chord: %s" % st["underruns"])
    check(int(ds["xrun"]) == 0, "dexed xruns: %s" % ds["xrun"])
    print("     cpu %s %% (max %s %%), dexed render max %s us of %.0f us"
          % (st["cpu"], st["cpumax"], ds["rendermax"], 128e6 / devkit.sample_rate()))

    print("PASS" if ok else "FAIL")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
