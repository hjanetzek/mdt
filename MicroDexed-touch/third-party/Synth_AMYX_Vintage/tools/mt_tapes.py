#!/usr/bin/env python3
"""MT's tapes: the files the `mt` plugin reads, from Michi71's PicoVintageSynthCollection.

The tapes are Taijiguy's recordings of a 1973 Mellotron M400S (serial #500), licensed CC BY 4.0,
cut by Michi71 to attack plus a crossfaded loop, one recording per three keys. The collection
carries them as generated C++ arrays (instruments/PicoFaceMT/src/data/mello_*.cpp, 7.78 MB). This
writes them as the plugin reads them: one file per tape, raw 16-bit little-endian mono PCM at
22.05 kHz, named as upstream MicroDexed-touch's VintageSynthCollection names them on its SD card
(tools/make_sd_samples.py there), so one folder serves both:

    tools/mt_tapes.py COLLECTION [DATA_ROOT]       DATA_ROOT/MELLOTRON/<TAPE>.RAW + CREDITS.txt
                                                   (default: $AMYX_DATA_DIR, else
                                                   ${XDG_DATA_HOME:-~/.local/share}/amyx)
    tools/mt_tapes.py COLLECTION SD/VINTAGE        MicroDexed-touch: the SD card's /VINTAGE
    --tapes flute,choir                            only the tapes with these words in their names
    --list                                         the tapes, their files and sizes

COLLECTION is a checkout of https://github.com/Michi71/PicoVintageSynthCollection (523cf0d).

For the plugin's sources and tests:

    tools/mt_tapes.py --bank COLLECTION OUT.cpp    the bank table (names, files, sizes, key zones)
                                                   third_party/PicoFaceMT/src/data/mello_tapes.cpp
    tools/mt_tapes.py --synth DATA_ROOT            test tapes: per key zone a sine at the zone's
                                                   root note, the size and loops of the real ones
                                                   (no recordings; the plugin can't tell)

SPDX-License-Identifier: GPL-3.0-or-later
"""
import argparse
import array
import math
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
BANK_CPP = os.path.join(HERE, "..", "third_party", "PicoFaceMT", "src", "data", "mello_tapes.cpp")
FOLDER = "MELLOTRON"
CREDIT = """Recordings: Taijiguy, Mellotron M400S serial #500 (1973).
Licensed under Creative Commons Attribution 4.0 International,
https://creativecommons.org/licenses/by/4.0/
Changed by Michi71 for PicoFaceMT (PicoVintageSynthCollection): each recording cut to its attack
plus a crossfaded loop, and one recording kept per three keys (tools/mt_sampleprep there).
Written as raw 16-bit little-endian PCM, 22050 Hz, by amyx-vintage's tools/mt_tapes.py.
Provided without warranty.
"""


def data_dir(collection):
    d = os.path.join(collection, "instruments", "PicoFaceMT", "src", "data")
    if not os.path.isfile(os.path.join(d, "mello_bank.cpp")):
        raise SystemExit("%s: not a PicoVintageSynthCollection checkout (no %s)" % (collection, d))
    return d


def collection_bank(collection):
    """[(name, label, base, zones, rate)] from the collection's mello_bank.cpp and mello_<base>.cpp"""
    d = data_dir(collection)
    with open(os.path.join(d, "mello_bank.cpp"), encoding="utf-8") as f:
        text = f.read()
    out = []
    for m in re.finditer(r'\{"([^"]+)",\s*"([^"]+)",\s*kPcm_(\w+),\s*kZones_\w+,\s*(\d+),\s*(\d+)\}', text):
        name, label, base, nz, rate = m.group(1), m.group(2), m.group(3), int(m.group(4)), int(m.group(5))
        with open(os.path.join(d, "mello_%s.cpp" % base), encoding="utf-8") as f:
            src = f.read()
        zm = re.search(r"Zone\s+kZones_%s\[\]\s*=\s*\{(.*?)\n\};" % re.escape(base), src, re.S)
        zones = [tuple(int(v) for v in z.split(",")) for z in re.findall(r"\{([^{}]*)\}", zm.group(1))]
        if len(zones) != nz:
            raise SystemExit("%s: %d zones, the bank says %d" % (base, len(zones), nz))
        out.append((name, label, base, zones, rate))
    if not out:
        raise SystemExit("no tapes in mello_bank.cpp")
    return out


def read_pcm(collection, base):
    path = os.path.join(data_dir(collection), "mello_%s.cpp" % base)
    with open(path, encoding="utf-8") as f:
        text = f.read()
    m = re.search(r"int16_t\s+kPcm_%s\s*\[\s*\]\s*=\s*\{" % re.escape(base), text)
    body = text[m.end():text.index("}", m.end())]
    body = re.sub(r"//[^\n]*|/\*.*?\*/", "", body, flags=re.S)
    data = array.array("h", (int(v) for v in body.split(",") if v.strip()))
    h = re.search(r"//[^\n]*?: (\d+) samples", text[:m.start()])
    n = int(h.group(1)) if h else len(data)
    if n != len(data):
        raise SystemExit("%s: %d samples, its header says %d" % (path, len(data), n))
    return data


def file_name(base):
    return base.upper() + ".RAW"


def plugin_bank():
    """[(name, file, samples, zones, rate)] from the plugin's table (mello_tapes.cpp)"""
    with open(BANK_CPP, encoding="utf-8") as f:
        text = f.read()
    zones = {}
    for m in re.finditer(r"const Zone kZones_(\w+)\[\] = \{(.*?)\n\};", text, re.S):
        zones[m.group(1)] = [tuple(int(v) for v in z.split(",")) for z in re.findall(r"\{([^{}]*)\}", m.group(2))]
    out = []
    for m in re.finditer(r'\{"([^"]+)",\s*"[^"]+",\s*"([^"]+)",\s*(\d+),\s*kZones_(\w+),\s*\d+,\s*(\d+)\}', text):
        out.append((m.group(1), m.group(2), int(m.group(3)), zones[m.group(4)], int(m.group(5))))
    return out


def write_bank(collection, out_path):
    bank = collection_bank(collection)
    lines = ["""// SPDX-License-Identifier: CC-BY-4.0
//
// The key zones of the tapes (see CREDITS): Taijiguy's recordings, Mellotron M400S serial #500
// (1973), licensed under Creative Commons Attribution 4.0 International,
// https://creativecommons.org/licenses/by/4.0/; cut by Michi71 for PicoFaceMT (attack plus a
// crossfaded loop, one recording per three keys). amyx: the bank without its recordings (they
// are files: tools/mt_tapes.py); the zones as in the collection's src/data/mello_*.cpp.
//
// Generated by amyx-vintage's tools/mt_tapes.py --bank -- do not edit.

#include "mello/bank.h"

namespace mello {
"""]
    for name, label, base, zones, rate in bank:
        lines.append("const Zone kZones_%s[] = {" % base)
        for z in zones:
            lines.append("    {%s}," % ", ".join(str(v) for v in z))
        lines.append("};\n")
    lines.append("const Instrument kBank[] = {")
    for name, label, base, zones, rate in bank:
        samples = max(z[5] for z in zones)   # the last zone's end
        pcm = read_pcm(collection, base)
        if len(pcm) != samples:
            raise SystemExit("%s: %d samples, its zones end at %d" % (base, len(pcm), samples))
        lines.append('    {"%s", "%s", "%s", %d, kZones_%s, %d, %d},' % (name, label, file_name(base), samples, base, len(zones), rate))
    lines.append("};")
    lines.append("const int kBankSize = %d;" % len(bank))
    lines.append("static_assert(sizeof(kBank) / sizeof(kBank[0]) <= kBankMax, \"bank.h: kBankMax\");\n")
    lines.append("}  // namespace mello")
    with open(out_path, "w", encoding="utf-8") as f:
        f.write("\n".join(lines) + "\n")
    print("%s: %d tapes" % (out_path, len(bank)))


def pick(names, words):
    return [n for n in names if words is None or any(w in n.lower() for w in words)]


def write_tapes(collection, dest, words, only_list):
    bank = collection_bank(collection)
    plugin = {f: s for _, f, s, _, _ in plugin_bank()}
    folder = os.path.join(dest, FOLDER)
    total = 0
    chosen = [b for b in bank if pick([b[0]], words)]
    for name, label, base, zones, rate in chosen:
        fname = file_name(base)
        if only_list:
            print("  %-22s %s/%-24s %5d KB" % (name, FOLDER, fname, plugin.get(fname, 0) * 2 // 1024))
            continue
        pcm = read_pcm(collection, base)
        if plugin.get(fname) != len(pcm):
            raise SystemExit("%s: %d samples, the plugin expects %s (another collection version?)" % (base, len(pcm), plugin.get(fname)))
        if sys.byteorder == "big":
            pcm.byteswap()
        os.makedirs(folder, exist_ok=True)
        with open(os.path.join(folder, fname), "wb") as f:
            pcm.tofile(f)
        total += len(pcm) * 2
        print("  %s/%-24s %5d KB  %s" % (FOLDER, fname, len(pcm) * 2 // 1024, name))
    if not only_list:
        with open(os.path.join(folder, "CREDITS.txt"), "w", encoding="utf-8") as f:
            f.write(CREDIT)
        print("%d tapes, %.1f MB in %s" % (len(chosen), total / 1048576.0, os.path.abspath(folder)))


def write_synth(dest, words):
    """test tapes: a sine at each zone's root (and the loop's samples after its end, as the real ones)"""
    folder = os.path.join(dest, FOLDER)
    os.makedirs(folder, exist_ok=True)
    for name, fname, samples, zones, rate in plugin_bank():
        if not pick([name], words):
            continue
        pcm = array.array("h", bytes(2 * samples))
        for lo, hi, root, cents, start, end, ls, le in zones:
            f = 440.0 * 2.0 ** ((root + cents / 100.0 - 69) / 12.0)
            for n in range(start, end):
                k = n if (le <= ls or n < le) else ls + (n - le)   # past the loop end: the loop's start again
                pcm[n] = int(round(12000.0 * math.sin(2.0 * math.pi * f * (k - start) / rate)))
        if sys.byteorder == "big":
            pcm.byteswap()
        with open(os.path.join(folder, fname), "wb") as fo:
            pcm.tofile(fo)
        print("  %s/%s (test tape: sines)" % (FOLDER, fname))


def default_root():
    d = os.environ.get("AMYX_DATA_DIR")
    if d:
        return d
    xdg = os.environ.get("XDG_DATA_HOME") or os.path.join(os.path.expanduser("~"), ".local", "share")
    return os.path.join(xdg, "amyx")


def main(argv):
    p = argparse.ArgumentParser(description="MT's tape files from PicoVintageSynthCollection")
    p.add_argument("args", nargs="*", help="COLLECTION [DATA_ROOT] | --bank COLLECTION OUT.cpp | --synth DATA_ROOT")
    p.add_argument("--bank", action="store_true", help="write the plugin's bank table")
    p.add_argument("--synth", action="store_true", help="write test tapes (sines) into DATA_ROOT")
    p.add_argument("--tapes", help="only the tapes with these words in their names, by comma")
    p.add_argument("--list", action="store_true", help="only list them")
    a = p.parse_args(argv)
    words = None if a.tapes is None else [w.strip().lower() for w in a.tapes.split(",") if w.strip()]
    if a.bank:
        if len(a.args) != 2:
            raise SystemExit("--bank COLLECTION OUT.cpp")
        write_bank(a.args[0], a.args[1])
    elif a.synth:
        write_synth(a.args[0] if a.args else default_root(), words)
    else:
        if not 1 <= len(a.args) <= 2:
            raise SystemExit("COLLECTION [DATA_ROOT]")
        write_tapes(a.args[0], a.args[1] if len(a.args) > 1 else default_root(), words, a.list)


if __name__ == "__main__":
    main(sys.argv[1:])
