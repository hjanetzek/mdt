#!/usr/bin/env python3
"""End-to-end MIDI -> audio latency of the t30 Dexed kernel, measured from the
host: the Scarlett 18i20 sends the notes (USB MIDI -> DIN OUT -> Pi DIN IN)
and records the Pi's line out on its analog inputs 1/2.

Both ends are put on the host's CLOCK_MONOTONIC timeline:
  - each note-on is stamped with time.monotonic() right before it is handed
    to ALSA (rtmidi);
  - the capture runs directly on hw:0,0 (PipeWire keeps the capture side of
    the Scarlett closed, so this does not disturb it) with ALSA MONOTONIC
    timestamps. Throughout the recording we pair snd_pcm_status' htstamp with
    the hardware frame position; a line fit (slope = Scarlett clock vs host
    clock) through the lower envelope of those pairs maps a frame number to
    the host time its USB packet was completed.

What the result therefore contains besides the Pi itself (estimates):
  host side before the wire : rtmidi/ALSA seq/usb-midi + USB OUT    ~0.2-1 ms
  DIN transmission (3 bytes): 30 bits @ 31250 baud                   0.96 ms
  capture side              : Scarlett ADC + DSP routing             ~0.4 ms
                              USB packet (125 us) + URB completion   ~0.1-0.3 ms
The capture-side part is subtracted (CAPTURE_CORR_MS) so the onset time is
"sound at the Scarlett input jack"; the MIDI side is reported, not subtracted.

  port/.venv/bin/python port/tools/dac_latency.py [--notes 20] [--wav out.wav]
"""
import argparse, ctypes as C, socket, statistics, sys, threading, time
import devkit
import numpy as np
import mido

RATE = 48000          # what PipeWire runs the Scarlett at (clock.allowed-rates)
CHANNELS = 20         # 18i20 Gen3 capture interface @ 48 kHz: 20 ch, S32_LE
CAPTURE_CORR_MS = 0.6  # ADC + DSP + USB packet: analog input -> URB completion

# --- minimal libasound binding ------------------------------------------------
asound = C.CDLL("libasound.so.2")
SND_PCM_STREAM_CAPTURE = 1
SND_PCM_FORMAT_S32_LE = 10
SND_PCM_ACCESS_RW_INTERLEAVED = 3
SND_PCM_TSTAMP_ENABLE = 1
SND_PCM_TSTAMP_TYPE_MONOTONIC = 1


class Timespec(C.Structure):
    _fields_ = [("tv_sec", C.c_long), ("tv_nsec", C.c_long)]


asound.snd_pcm_readi.restype = C.c_long
asound.snd_pcm_readi.argtypes = [C.c_void_p, C.c_void_p, C.c_ulong]
asound.snd_pcm_status_get_avail.restype = C.c_ulong
asound.snd_strerror.restype = C.c_char_p


def check(rc, what):
    if rc < 0:
        raise RuntimeError("%s: %s" % (what, asound.snd_strerror(rc).decode()))
    return rc


class Capture:
    """Records channels 0/1 of hw:0,0 and logs (host time, frame) pairs."""

    def __init__(self, device="hw:0,0"):
        self.pcm = C.c_void_p()
        check(asound.snd_pcm_open(C.byref(self.pcm), device.encode(),
                                  SND_PCM_STREAM_CAPTURE, 0), "open " + device)
        check(asound.snd_pcm_set_params(self.pcm, SND_PCM_FORMAT_S32_LE,
                                        SND_PCM_ACCESS_RW_INTERLEAVED, CHANNELS,
                                        RATE, 0, 20000), "set_params")
        sw = C.c_void_p()
        asound.snd_pcm_sw_params_malloc(C.byref(sw))
        asound.snd_pcm_sw_params_current(self.pcm, sw)
        check(asound.snd_pcm_sw_params_set_tstamp_mode(self.pcm, sw, SND_PCM_TSTAMP_ENABLE), "tstamp_mode")
        check(asound.snd_pcm_sw_params_set_tstamp_type(self.pcm, sw, SND_PCM_TSTAMP_TYPE_MONOTONIC), "tstamp_type")
        check(asound.snd_pcm_sw_params(self.pcm, sw), "sw_params")
        asound.snd_pcm_sw_params_free(sw)
        buf, per = C.c_ulong(), C.c_ulong()
        asound.snd_pcm_get_params(self.pcm, C.byref(buf), C.byref(per))
        self.period = per.value
        self.status = C.c_void_p()
        asound.snd_pcm_status_malloc(C.byref(self.status))
        self.chunks, self.stamps = [], []   # stamps: (host time s, hw frame)
        self.frames = 0
        self.running = True
        self.thread = threading.Thread(target=self._run, daemon=True)

    def start(self):
        check(asound.snd_pcm_start(self.pcm), "start")
        self.thread.start()

    def _run(self):
        block = np.empty((self.period, CHANNELS), dtype=np.int32)
        ts = Timespec()
        while self.running:
            n = asound.snd_pcm_readi(self.pcm, block.ctypes.data, self.period)
            if n < 0:
                raise RuntimeError("readi: %s" % asound.snd_strerror(n).decode())
            self.chunks.append(block[:n, :2].copy())
            self.frames += n
            # status: htstamp = when the kernel read the hw pointer, avail =
            # frames past what we have read -> hw frame position at htstamp
            asound.snd_pcm_status(self.pcm, self.status)
            asound.snd_pcm_status_get_htstamp(self.status, C.byref(ts))
            avail = asound.snd_pcm_status_get_avail(self.status)
            self.stamps.append((ts.tv_sec + ts.tv_nsec * 1e-9, self.frames + avail))

    def stop(self):
        self.running = False
        self.thread.join()
        asound.snd_pcm_close(self.pcm)
        return np.concatenate(self.chunks).astype(np.float64) / 2**31

    def frame_to_time(self):
        """Fit host_time = t0 + frame * k. The slope comes from a least-squares
        fit; the intercept from the lower envelope, because every stamp is
        taken at or after the URB completion that advanced the pointer."""
        t = np.array([s[0] for s in self.stamps])
        f = np.array([s[1] for s in self.stamps], dtype=np.float64)
        k = np.polyfit(f, t, 1)[0]
        resid = t - f * k
        t0 = np.percentile(resid, 1)          # robust lower envelope
        spread = (np.percentile(resid, 50) - t0) * 1e3
        return (lambda frame: t0 + frame * k), k * RATE, spread


def ctl(host, cmd, timeout=3.0):
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.settimeout(timeout)
    s.sendto(cmd.encode(), (host, 5000))
    return s.recv(1024).decode()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--host", default=devkit.pi_host())
    ap.add_argument("--port", default="Scarlett")
    ap.add_argument("--notes", type=int, default=20)
    ap.add_argument("--note", type=int, default=81)
    ap.add_argument("--spacing", type=float, default=0.3)
    ap.add_argument("--wav", help="also save the recording (stereo, 48 kHz)")
    a = ap.parse_args()

    try:
        ctl(a.host, "midistats")
    except socket.timeout:
        sys.exit("Pi control port does not answer")
    out = mido.open_output([n for n in mido.get_output_names() if a.port in n][0])

    cap = Capture()
    cap.start()
    time.sleep(0.5)
    ctl(a.host, "init")             # single sine operator, instant attack
    time.sleep(0.3)

    sends = []
    on = mido.Message("note_on", note=a.note, velocity=127)
    off = mido.Message("note_off", note=a.note)
    for _ in range(a.notes):
        t = time.monotonic()
        out.send(on)
        sends.append((t + time.monotonic()) / 2)   # send() takes ~10-50 us
        time.sleep(a.spacing / 2)
        out.send(off)
        time.sleep(a.spacing / 2)
    time.sleep(0.2)
    x = cap.stop()
    stats = ctl(a.host, "midistats")

    if a.wav:
        import wave
        with wave.open(a.wav, "wb") as w:
            w.setnchannels(2); w.setsampwidth(2); w.setframerate(RATE)
            w.writeframes((np.clip(x, -1, 1) * 32767).astype("<i2").tobytes())

    f2t, ratio, spread = cap.frame_to_time()
    tframe = f2t(np.arange(len(x)))
    env = np.abs(x).max(axis=1)

    lat = []
    for i, ts in enumerate(sends):
        i0 = np.searchsorted(tframe, ts - 0.02)
        i1 = np.searchsorted(tframe, ts)
        i2 = np.searchsorted(tframe, ts + 0.06)
        noise, seg = env[i0:i1], env[i1:i2]
        if len(seg) == 0 or seg.max() < 10 * max(noise.max(), 1e-5):
            print("note %2d: no onset (peak %.4f, noise %.4f)" % (i, seg.max() if len(seg) else 0, noise.max()))
            continue
        thr = max(4 * noise.max(), 0.02 * seg.max())
        j = i1 + np.argmax(seg > thr)
        lat.append((tframe[j] - ts) * 1e3 - CAPTURE_CORR_MS)

    print("Pi midistats: %s" % stats.strip())
    print("capture: period %d frames, clock ratio Scarlett/host %.6f, "
          "stamp spread above envelope (median) %.2f ms" % (cap.period, ratio, spread))
    if not lat:
        sys.exit("no onsets detected")
    print("MIDI send -> onset at Scarlett input (n=%d of %d):" % (len(lat), a.notes))
    print("  min %.2f  mean %.2f  max %.2f ms  stdev %.2f  p-p %.2f ms"
          % (min(lat), statistics.mean(lat), max(lat),
             statistics.pstdev(lat), max(lat) - min(lat)))
    print("  per note:", " ".join("%.2f" % v for v in lat))
    print("  includes host MIDI out + USB (~0.2-1 ms) and DIN 3 bytes (0.96 ms);"
          " capture side (%.1f ms) already subtracted" % CAPTURE_CORR_MS)
    return 0


if __name__ == "__main__":
    sys.exit(main())
