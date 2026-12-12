#!/usr/bin/env python3
"""
sdcontent.py - the SD card content for MicroDexed-touch builds: a copy of
MicroDexed-touch/addon/SD in which every WAV file is at the engine's sample
rate (MDT's sample loader plays any WAV file at that rate: off pitch at
another), resampled in high quality where it isn't, 16-bit PCM with TPDF
dither. (addon/SD is 44.1 kHz content, five drum samples 48 kHz and one 30
kHz: at 48 kHz the 44.1 kHz ones would play 1.5 semitones sharp.)

  sdcontent.py [--rate N] [--resampler auto|soxr|sox|scipy] [--src DIR] OUTDIR

  --rate       the target rate: the build's MDT_SAMPLE_RATE (default: the
               ports' rate, port/sample-rate.mk: 48000; the Teensy's: 44100)
  --resampler  soxr: ffmpeg's aresample with libsoxr at 28-bit precision;
               sox: sox "rate -v -I" (very high quality, intermediate phase);
               scipy: scipy.signal.resample_poly with a Kaiser window
               (beta 12); auto: the first of these that is installed
  --src        the content (default: MicroDexed-touch/addon/SD)

OUTDIR is made afresh. The other files are copied as they are. The WAV
files are written plain (RIFF, fmt, data: what wavheaderparser.h reads),
without other chunks. The Linux build's SD card (mdt --sd OUTDIR), and used
by mksdimage.sh --rate / --resampler, the tests and the packages.
"""
import argparse
import os
import re
import shutil
import subprocess
import sys
import wave

PORT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
MDT = os.path.join(PORT, "..", "MicroDexed-touch")


def port_rate():
    """the ports' builds' rate (sample-rate.mk, also read by their builds)"""
    with open(os.path.join(PORT, "sample-rate.mk")) as f:
        return int(re.search(r"^PORT_SAMPLE_RATE\s*=\s*(\d+)", f.read(), re.M).group(1))


def have(cmd):
    return shutil.which(cmd) is not None


def have_soxr():
    if not have("ffmpeg"):
        return False
    out = subprocess.run(["ffmpeg", "-hide_banner", "-buildconf"], capture_output=True, text=True).stdout
    return "libsoxr" in out


def have_scipy():
    try:
        import numpy, scipy.signal  # noqa: F401
        return True
    except ImportError:
        return False


RESAMPLERS = ("soxr", "sox", "scipy")
AVAILABLE = {"soxr": have_soxr, "sox": lambda: have("sox"), "scipy": have_scipy}


def read_wav(path):
    """(channels, rate, s16 frames as bytes); None if not 16-bit PCM"""
    try:
        with wave.open(path, "rb") as w:
            if w.getsampwidth() != 2 or w.getcomptype() != "NONE":
                return None
            return w.getnchannels(), w.getframerate(), w.readframes(w.getnframes())
    except (wave.Error, EOFError):
        return None


def resample_soxr(path, channels, rate, target):
    return subprocess.run(
        ["ffmpeg", "-hide_banner", "-loglevel", "error", "-i", path,
         "-af", "aresample=resampler=soxr:precision=28:dither_method=triangular",
         "-ar", str(target), "-ac", str(channels), "-f", "s16le", "-"],
        check=True, capture_output=True).stdout


def resample_sox(path, channels, rate, target):
    return subprocess.run(
        ["sox", path, "-t", "raw", "-e", "signed-integer", "-b", "16", "-L", "-",
         "rate", "-v", "-I", str(target), "dither", "-s"],
        check=True, capture_output=True).stdout


def resample_scipy(path, channels, rate, target, frames):
    import math
    import numpy as np
    from scipy.signal import resample_poly
    x = np.frombuffer(frames, dtype="<i2").astype(np.float64).reshape(-1, channels) / 32768.0
    g = math.gcd(rate, target)
    y = resample_poly(x, target // g, rate // g, axis=0, window=("kaiser", 12.0))
    # TPDF dither of one LSB, then 16 bit
    rng = np.random.default_rng(0)
    y = y * 32768.0 + rng.random(y.shape) - rng.random(y.shape)
    return np.clip(np.round(y), -32768, 32767).astype("<i2").tobytes()


def write_wav(path, channels, rate, frames):
    with wave.open(path, "wb") as w:
        w.setnchannels(channels)
        w.setsampwidth(2)
        w.setframerate(rate)
        w.writeframes(frames)


def main():
    ap = argparse.ArgumentParser(description=(__doc__ or "").split("\n\n")[0])
    ap.add_argument("--rate", type=int, default=None)
    ap.add_argument("--resampler", choices=("auto",) + RESAMPLERS, default="auto")
    ap.add_argument("--src", default=os.path.join(MDT, "addon", "SD"))
    ap.add_argument("outdir")
    args = ap.parse_args()

    target = args.rate or port_rate()
    resampler = args.resampler
    if resampler == "auto":
        resampler = next((r for r in RESAMPLERS if AVAILABLE[r]()), None)
    elif not AVAILABLE[resampler]():
        sys.exit(f"sdcontent.py: resampler {resampler} not installed")

    if os.path.exists(args.outdir):
        shutil.rmtree(args.outdir)
    converted, skipped = 0, []
    for root, dirs, files in os.walk(args.src):
        dirs.sort()
        rel = os.path.relpath(root, args.src)
        out = os.path.normpath(os.path.join(args.outdir, rel))
        os.makedirs(out, exist_ok=True)
        for name in sorted(files):
            src, dst = os.path.join(root, name), os.path.join(out, name)
            info = read_wav(src) if name.lower().endswith(".wav") else None
            if info is None or info[1] == target:
                shutil.copy2(src, dst)
                if name.lower().endswith(".wav") and info is None:
                    skipped.append(os.path.join(rel, name))
                continue
            channels, rate, frames = info
            if resampler is None:
                sys.exit("sdcontent.py: no resampler (ffmpeg with libsoxr, sox, or python3 scipy)")
            if resampler == "scipy":
                data = resample_scipy(src, channels, rate, target, frames)
            else:
                data = (resample_soxr if resampler == "soxr" else resample_sox)(src, channels, rate, target)
            write_wav(dst, channels, target, data)
            converted += 1
            print(f"{os.path.join(rel, name)}: {rate} -> {target} Hz ({resampler})")

    print(f"{args.outdir}: {converted} WAV files resampled to {target} Hz"
          + (f", {len(skipped)} not 16-bit PCM (copied as they are): {', '.join(skipped)}" if skipped else ""))


if __name__ == "__main__":
    main()
