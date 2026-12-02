#!/usr/bin/env python3
"""obxd_fxb.py - OB-Xd 2 banks (.fxb) to the OB plugin's preset table.

Reads OB-Xd 2.x banks (VST2 'CcnK' / 'FBCh' with OB-Xd's chunk: 'VC2!', a
little-endian length, the state as XML: <discoDSP><programs><program
programName=... voiceCount=... Val_0=... Val_79=.../>), and writes the preset
table of MDT's synth plugin OB (MicroDexed-touch/third-party/Synth_OB:
include/ob_volkov.h, src/ob_volkov.cpp): one bank per .fxb, the programs
named "Default" skipped, each program as OB_PARAM_COUNT values 0..65535 in
the order of ob_params.h (PARAM_ORDER below mirrors it).

The translation is two steps, both upstream's laws:
  1. OB-Xd 2 -> OB-Xf: OB-Xf's own importer (src/state/ObxdImporter.cpp,
     OB-Xf 6ae74ad: the parameter indices "frozen as they are written to
     disk", OB-Xd 2.19's ParamsEnum.h, and the rescaling between the two
     engines: attack times / 3, crossmod, PW offset, PW envelope, pitch
     envelope 36 -> 40 semitones, noise through logsc, LFO rate curves, the
     octave reference);
  2. OB-Xf -> OB_Engine (the PicoFaceOB port with MDT's parameters): the
     collection's tools/ob_fxp_to_presets.py (the invert switches folded into
     the bipolar envelope amounts, LFO depths, synced rates at 120 BPM),
     with MDT's additions taken directly (unison, detune, transpose, tune,
     velocity, retrigger, LFO destinations, the four slops, LFO waveform sums).

Not translated (the engine hasn't them): the per-voice pan (OB_Engine is
mono), the voice count (MDT's Voices is the slot's, not the patch's; it only
caps unison: min(8, voices) per key as OB-Xf's 8 unison voices), "warm"
(oversampling), bend on osc 2 only, the vibrato rate, as-played allocation and
economy mode. The bank's "OB-Xd 3" sibling (discoDSP's OB-Xd 3, 97 values,
some rescaled) is a later layout this tool refuses.

Usage:
  port/tools/obxd_fxb.py BANK.fxb ... [--names Keys,Pads,...] [--credit TEXT]
        [--out-dir MicroDexed-touch/third-party/Synth_OB]
  port/tools/obxd_fxb.py "tmp/OB-Xd 2/Volkov Keys.fxb" ... --names Keys,Pads,Bass,Leads,Drums
"""

import argparse
import math
import os
import re
import struct
import sys
import unicodedata

# ob_params.h's order (MUST match the enum, MDT's appended parameters included)
PARAM_ORDER = [
    "OSC1_MIX", "OSC2_MIX", "OSC2_DETUNE", "OSC1_SAW", "OSC1_PULSE",
    "OSC2_SAW", "OSC2_PULSE", "PULSE_WIDTH", "PW_OFFSET", "OSC_SYNC",
    "CROSSMOD", "NOISE_MIX", "NOISE_COLOR", "RINGMOD_MIX", "OSC1_PITCH",
    "OSC2_PITCH", "BRIGHTNESS", "CUTOFF", "RESONANCE", "FOUR_POLE",
    "FILTER_ENV_AMT", "FILTER_KEYTRACK", "MULTIMODE", "PUSH_2POLE",
    "BP_BLEND", "XPANDER", "XPANDER_MODE", "FILT_ATTACK", "FILT_DECAY", "FILT_SUSTAIN",
    "FILT_RELEASE", "ENV_TO_PITCH", "ENV_PITCH_BOTH", "ENV_TO_PW",
    "ENV_PW_BOTH", "AMP_ATTACK", "AMP_DECAY", "AMP_SUSTAIN", "AMP_RELEASE",
    "LFO_RATE", "LFO_WAVE", "LFO_TO_PITCH", "LFO_TO_PW", "LFO_TO_CUTOFF",
    "LFO_TO_VOL", "PORTAMENTO", "VOICE_SLOP", "VOLUME", "BEND_RANGE",
    # MDT: appended
    "UNISON", "UNISON_DETUNE", "TRANSPOSE", "TUNE", "VEL_TO_AMP", "VEL_TO_FILTER",
    "ENV_LEGATO", "LFO_PITCH_DEST", "LFO_PW_DEST", "ENV_SLOP", "PORTA_SLOP", "LEVEL_SLOP",
]

# OB-Xd 2's parameter indices (OB-Xf's ObxdImporter.cpp, OB-Xd ParamsEnum.h 2.19)
(UNDEFINED, MIDILEARN, VOLUME, VOICE_COUNT, TUNE, OCTAVE, BENDRANGE, BENDOSC2, LEGATOMODE,
 BENDLFORATE, VFLTENV, VAMPENV, ASPLAYEDALLOCATION, PORTAMENTO, UNISON, UDET, OSC2_DET,
 LFOFREQ, LFOSINWAVE, LFOSQUAREWAVE, LFOSHWAVE, LFO1AMT, LFO2AMT, LFOOSC1, LFOOSC2,
 LFOFILTER, LFOPW1, LFOPW2, OSC2HS, XMOD, OSC1P, OSC2P, OSCQuantize, OSC1Saw, OSC1Pul,
 OSC2Saw, OSC2Pul, PW, BRIGHTNESS, ENVPITCH, OSC1MIX, OSC2MIX, NOISEMIX, FLT_KF, CUTOFF,
 RESONANCE, MULTIMODE, FILTER_WARM, BANDPASS, FOURPOLE, ENVELOPE_AMT, LATK, LDEC, LSUS,
 LREL, FATK, FDEC, FSUS, FREL, ENVDER, FILTERDER, PORTADER, PAN1, PAN2, PAN3, PAN4, PAN5,
 PAN6, PAN7, PAN8, UNLEARN, ECONOMY_MODE, LFO_SYNC, PW_ENV, PW_ENV_BOTH, ENV_PITCH_BOTH,
 FENV_INVERT, PW_OSC2_OFS, LEVEL_DIF, SELF_OSC_PUSH, XD_PARAM_COUNT) = range(81)

# OB-Xf's tempo-synced LFO rates (ObxfPort.h syncedRates) and OB-Xd's 9 buckets onto them
SYNCED_RATES = [1/12, 1/8, 1/6, 3/16, 1/4, 1/3, 3/8, 1/2, 2/3, 3/4,
                1.0, 3/2, 4/3, 2.0, 8/3, 3.0, 4.0, 6.0, 8.0, 12.0, 16.0]
XD_TO_XF_SYNC = [1, 4, 5, 7, 10, 11, 13, 15, 16]

MAX_UNISON = 8
NAME_MAX = 20


def logsc(p, lo, hi, roll=19.0):
    return ((math.exp(p * math.log(roll + 1.0)) - 1.0) / roll) * (hi - lo) + lo


def invlogsc(y, lo, hi, roll=19.0):
    t = roll * (y - lo) / (hi - lo) + 1.0
    if t <= 0.0:
        return 0.0
    return min(max(math.log(t) / math.log(roll + 1.0), 0.0), 1.0)


def cround(x):  # std::round: half away from zero
    return math.floor(x + 0.5) if x >= 0 else -math.floor(-x + 0.5)


def read_fxb(path):
    """The programs of an OB-Xd bank: [{attribute: text}], in bank order."""
    d = open(path, "rb").read()
    if len(d) < 160 or d[0:4] != b"CcnK" or d[8:12] != b"FBCh":
        raise ValueError("%s: not a VST2 chunk bank (CcnK / FBCh)" % path)
    if d[16:20] != b"Obxd":
        raise ValueError("%s: not an OB-Xd bank (fxID %r)" % (path, d[16:20]))
    (size,) = struct.unpack(">i", d[156:160])
    chunk = d[160:160 + size]
    if chunk[:4] == b"VC2!":
        (n,) = struct.unpack("<I", chunk[4:8])
        xml = chunk[8:8 + n].decode("utf-8", errors="replace")
    else:
        raise ValueError("%s: no 'VC2!' XML chunk (JUCE binary state is not supported)" % path)
    head = re.search(r"<discoDSP([^>]*)>", xml)
    if head and "versionInfo" in head.group(1):
        raise ValueError("%s: an OB-Xd 3 bank (%s): use the OB-Xd 2 one" % (path, head.group(1).strip()))
    progs = []
    for p in re.findall(r"<program ([^>]*?)/?>", xml):
        progs.append(dict(re.findall(r'([A-Za-z0-9_]+)="([^"]*)"', p)))
    return progs


def unescape(s):
    return (s.replace("&lt;", "<").replace("&gt;", ">").replace("&quot;", '"')
            .replace("&apos;", "'").replace("&amp;", "&"))


def clean_name(raw):
    s = unicodedata.normalize("NFKD", unescape(raw)).encode("ascii", "ignore").decode()
    s = "".join(c if 32 <= ord(c) < 127 else "?" for c in s).strip()
    s = s.replace("\\", "/").replace('"', "'")
    return (s or "Unnamed")[:NAME_MAX]


def translate(attrs):
    """One OB-Xd 2 program -> {PARAM_ORDER name: 0..1}, plus notes on what was lost."""
    def val(k, default=0.0):
        v = attrs.get("Val_%d" % k, attrs.get(str(k)))
        try:
            return float(v) if v is not None else default
        except ValueError:
            return default

    lost = []
    # ---- step 1: OB-Xd 2 -> OB-Xf (ObxdImporter::translateProgramFromXml) ----
    xf = {}
    new_format = "voiceCount" in attrs
    transpose = int(cround(val(OCTAVE) * 4.0) + 1)   # OB-Xd's middle C was an octave high
    xf["Volume"] = val(VOLUME)
    xf["Tune"] = val(TUNE)
    xf["Transpose"] = min(max(transpose, 0), 4) * 0.25
    vc = val(VOICE_COUNT) * (1.0 if new_format else 0.25)
    voices = min(max(int(cround(vc * 31.0)) + 1, 1), 32)   # OB-Xd's law (1 + round(v * 31))
    xf["Portamento"] = val(PORTAMENTO)
    xf["Unison"] = val(UNISON)
    xf["UnisonDetune"] = invlogsc(logsc(val(UDET), 0.001, 0.90), 0.001, 1.0)
    xf["EnvLegatoMode"] = val(LEGATOMODE)
    p1, p2 = val(OSC1P) * 48.0, val(OSC2P) * 48.0
    if p1 <= 36.0 and p2 <= 36.0 and transpose > 4:
        p1 += 12.0
        p2 += 12.0
    if val(OSCQuantize) > 0.5:
        p1, p2 = float(int(p1)), float(int(p2))
    xf["Osc1Pitch"], xf["Osc2Pitch"] = p1 / 48.0, p2 / 48.0
    xf["Osc2Detune"] = val(OSC2_DET)
    xf["Osc1SawWave"], xf["Osc1PulseWave"] = val(OSC1Saw), val(OSC1Pul)
    xf["Osc2SawWave"], xf["Osc2PulseWave"] = val(OSC2Saw), val(OSC2Pul)
    xf["OscSync"] = val(OSC2HS)
    xf["OscCrossmod"] = val(XMOD) * 0.5                      # 24 -> 48 semitones
    xf["OscPW"] = val(PW)
    xf["Osc2PWOffset"] = val(PW_OSC2_OFS) * (0.75 / 0.95)
    xf["EnvToPWAmount"] = val(PW_ENV) * (0.85 / 1.0555555555)
    xf["EnvToPWBothOscs"] = val(PW_ENV_BOTH)
    xf["EnvToPitchAmount"] = val(ENVPITCH) * (36.0 / 40.0)
    xf["EnvToPitchBothOscs"] = val(ENV_PITCH_BOTH)
    xf["OscBrightness"] = val(BRIGHTNESS)
    xf["Osc1Vol"], xf["Osc2Vol"] = val(OSC1MIX), val(OSC2MIX)
    xf["NoiseVol"] = logsc(val(NOISEMIX), 0.0, 1.0, 35.0)
    xf["FilterCutoff"], xf["FilterResonance"] = val(CUTOFF), val(RESONANCE)
    xf["FilterMode"], xf["Filter2PoleBPBlend"] = val(MULTIMODE), val(BANDPASS)
    xf["Filter4PoleMode"], xf["Filter2PolePush"] = val(FOURPOLE), val(SELF_OSC_PUSH)
    xf["FilterKeyTrack"], xf["FilterEnvAmount"] = val(FLT_KF), val(ENVELOPE_AMT)
    xf["FilterEnvInvert"] = val(FENV_INVERT)
    # attack: OB-Xf's envelope takes 3x the time of OB-Xd's for the same value
    xf["AmpEnvAttack"] = invlogsc(logsc(val(LATK), 4.0, 60000.0, 900.0) / 3.0, 4.0, 60000.0, 900.0)
    xf["AmpEnvDecay"], xf["AmpEnvSustain"], xf["AmpEnvRelease"] = val(LDEC), val(LSUS), val(LREL)
    xf["VelToAmpEnv"] = val(VAMPENV)
    xf["FilterEnvAttack"] = invlogsc(logsc(val(FATK), 1.0, 60000.0, 900.0) / 3.0, 1.0, 60000.0, 900.0)
    xf["FilterEnvDecay"], xf["FilterEnvSustain"], xf["FilterEnvRelease"] = val(FDEC), val(FSUS), val(FREL)
    xf["VelToFilterEnv"] = val(VFLTENV)
    sync = val(LFO_SYNC) > 0.5
    if sync:
        xf["LFO1Rate"] = XD_TO_XF_SYNC[min(max(int(val(LFOFREQ) * 8.0), 0), 8)] / 20.0
    else:
        xf["LFO1Rate"] = invlogsc(logsc(val(LFOFREQ), 0.0, 50.0, 120.0), 0.0, 250.0, 3775.0)
    xf["LFO1ModAmount1"], xf["LFO1ModAmount2"] = val(LFO1AMT), val(LFO2AMT)
    xf["PortamentoSlop"], xf["FilterSlop"] = val(PORTADER), val(FILTERDER)
    xf["EnvelopeSlop"], xf["LevelSlop"] = val(ENVDER), val(LEVEL_DIF)

    # ---- step 2: OB-Xf -> OB_Engine (ob_fxp_to_presets.py convert(), MDT's additions) ----
    if sync:   # the synced rate at 120 BPM (OB_Engine has no tempo)
        idx = int(cround(min(max(xf["LFO1Rate"], 0.0), 1.0) * (len(SYNCED_RATES) - 1)))
        rate = invlogsc(2.0 * SYNCED_RATES[idx], 0.0, 250.0, 3775.0)
        lost.append("LFO sync (rate at 120 BPM)")
    else:
        rate = xf["LFO1Rate"]
    sine, square, sh = val(LFOSINWAVE) > 0.5, val(LFOSQUAREWAVE) > 0.5, val(LFOSHWAVE) > 0.5
    wave = {(True, False, False): 0, (False, True, False): 3, (False, False, True): 4,
            (True, True, False): 5, (True, False, True): 6, (False, True, True): 7,
            (True, True, True): 8, (False, False, False): 9}[(sine, square, sh)]
    o1, o2 = val(LFOOSC1) > 0.5, val(LFOOSC2) > 0.5
    w1, w2 = val(LFOPW1) > 0.5, val(LFOPW2) > 0.5
    # one depth per target in the port; OB-Xd's amount 1 drives pitch and cutoff alike
    lfo_pitch = xf["LFO1ModAmount1"] if (o1 or o2) else 0.0
    lfo_cut = xf["LFO1ModAmount1"] if val(LFOFILTER) > 0.5 else 0.0
    lfo_pw = xf["LFO1ModAmount2"] if (w1 or w2) else 0.0
    pitch_dest = 0.0 if (o1 == o2) else (0.5 if o1 else 1.0)
    pw_dest = 0.0 if (w1 == w2) else (0.5 if w1 else 1.0)

    f_inv = xf["FilterEnvInvert"] > 0.5   # OB-Xf's invert flips the envelope for pitch and PW too
    env_amt = 0.5 + (-0.5 if f_inv else 0.5) * xf["FilterEnvAmount"]
    env_pitch = 0.5 + 0.5 * (-1.0 if f_inv else 1.0) * xf["EnvToPitchAmount"]
    env_pw = 0.5 + 0.5 * (-1.0 if f_inv else 1.0) * xf["EnvToPWAmount"]

    unison = min(MAX_UNISON, voices) if xf["Unison"] > 0.5 else 1
    legato = min(max(int(xf["EnvLegatoMode"] * 3.0), 0), 3)   # OB-Xf: (int)(v * 3)

    v = {
        "OSC1_MIX": xf["Osc1Vol"], "OSC2_MIX": xf["Osc2Vol"], "OSC2_DETUNE": xf["Osc2Detune"],
        "OSC1_SAW": xf["Osc1SawWave"], "OSC1_PULSE": xf["Osc1PulseWave"],
        "OSC2_SAW": xf["Osc2SawWave"], "OSC2_PULSE": xf["Osc2PulseWave"],
        "PULSE_WIDTH": xf["OscPW"], "PW_OFFSET": xf["Osc2PWOffset"],
        "OSC_SYNC": xf["OscSync"], "CROSSMOD": xf["OscCrossmod"],
        "NOISE_MIX": xf["NoiseVol"], "NOISE_COLOR": 0.0, "RINGMOD_MIX": 0.0,
        "OSC1_PITCH": xf["Osc1Pitch"], "OSC2_PITCH": xf["Osc2Pitch"],
        "BRIGHTNESS": xf["OscBrightness"],
        "CUTOFF": xf["FilterCutoff"], "RESONANCE": xf["FilterResonance"],
        "FOUR_POLE": xf["Filter4PoleMode"], "FILTER_ENV_AMT": env_amt,
        "FILTER_KEYTRACK": xf["FilterKeyTrack"], "MULTIMODE": xf["FilterMode"],
        "PUSH_2POLE": xf["Filter2PolePush"], "BP_BLEND": xf["Filter2PoleBPBlend"],
        "XPANDER": 0.0, "XPANDER_MODE": 0.0,
        "FILT_ATTACK": xf["FilterEnvAttack"], "FILT_DECAY": xf["FilterEnvDecay"],
        "FILT_SUSTAIN": xf["FilterEnvSustain"], "FILT_RELEASE": xf["FilterEnvRelease"],
        "ENV_TO_PITCH": env_pitch, "ENV_PITCH_BOTH": xf["EnvToPitchBothOscs"],
        "ENV_TO_PW": env_pw, "ENV_PW_BOTH": xf["EnvToPWBothOscs"],
        "AMP_ATTACK": xf["AmpEnvAttack"], "AMP_DECAY": xf["AmpEnvDecay"],
        "AMP_SUSTAIN": xf["AmpEnvSustain"], "AMP_RELEASE": xf["AmpEnvRelease"],
        "LFO_RATE": rate, "LFO_WAVE": wave / 9.0,
        "LFO_TO_PITCH": lfo_pitch, "LFO_TO_PW": lfo_pw, "LFO_TO_CUTOFF": lfo_cut,
        "LFO_TO_VOL": 0.0,
        "PORTAMENTO": xf["Portamento"], "VOICE_SLOP": xf["FilterSlop"],
        "VOLUME": xf["Volume"], "BEND_RANGE": 0.0,   # a performance switch (applyPreset() skips it)
        "UNISON": (unison - 1) / (MAX_UNISON - 1.0), "UNISON_DETUNE": xf["UnisonDetune"],
        "TRANSPOSE": xf["Transpose"], "TUNE": xf["Tune"],
        "VEL_TO_AMP": xf["VelToAmpEnv"], "VEL_TO_FILTER": xf["VelToFilterEnv"],
        "ENV_LEGATO": legato / 3.0,
        "LFO_PITCH_DEST": pitch_dest, "LFO_PW_DEST": pw_dest,
        "ENV_SLOP": xf["EnvelopeSlop"], "PORTA_SLOP": xf["PortamentoSlop"],
        "LEVEL_SLOP": xf["LevelSlop"],
    }
    assert set(v) == set(PARAM_ORDER), set(v) ^ set(PARAM_ORDER)
    if any(abs(val(k) - 0.5) > 0.01 for k in range(PAN1, PAN8 + 1)):
        lost.append("pan")
    if val(FILTER_WARM) > 0.5:
        lost.append("warm (oversampling)")
    if val(BENDOSC2) > 0.5:
        lost.append("bend on osc 2 only")
    return [min(max(v[k], 0.0), 1.0) for k in PARAM_ORDER], unison, lost


HEADER_H = """\
// ob_volkov.h - the OB plugin's presets: {credit}
//
// GENERATED by port/tools/obxd_fxb.py from the OB-Xd 2 banks (.fxb) - do not
// edit by hand, rerun the tool. {stats}
// Values in ob_params.h's order, 0..65535 for 0..1 (OB_Engine::applyPreset()).
//
// The presets: CC0 1.0 Universal (public domain dedication). The engine and
// this file's code: GPL-3.0-or-later, as Synth_OB.
#ifndef OB_VOLKOV_H
#define OB_VOLKOV_H

#include <stdint.h>
#include "ob_params.h"

#define OB_VOLKOV_BANKS {banks}
#define OB_VOLKOV_PRESETS {total}
#define OB_VOLKOV_BANK_MAX {maxbank}   // the largest bank's programs
#define OB_VOLKOV_NAME 21              // a name's bytes (NUL included)
static_assert(OB_PARAM_COUNT == {nparams}, "ob_volkov.h is out of step with ob_params.h: rerun port/tools/obxd_fxb.py");

struct ObBank
{{
    const char* name;  // up to 6 characters (MDT's value names)
    uint16_t first;    // in obVolkovValues / obVolkovNames
    uint16_t count;
}};

extern const ObBank obVolkovBanks[OB_VOLKOV_BANKS];
extern const char obVolkovNames[OB_VOLKOV_PRESETS][OB_VOLKOV_NAME];
extern const uint16_t obVolkovValues[OB_VOLKOV_PRESETS][OB_PARAM_COUNT];

#endif // OB_VOLKOV_H
"""

HEADER_C = """\
// ob_volkov.cpp - the OB plugin's presets: {credit}
//
// GENERATED by port/tools/obxd_fxb.py - do not edit by hand. {stats}
// The presets: CC0 1.0 Universal. The code: GPL-3.0-or-later, as Synth_OB.

#include "ob_volkov.h"

"""


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("banks", nargs="+", help="OB-Xd 2 .fxb files, one bank each, in order")
    ap.add_argument("--names", help="the banks' names (up to 6 characters, comma-separated)")
    ap.add_argument("--credit", default="the Volkov Sound Library for OB-Xd (CC0 1.0), by Volkov")
    ap.add_argument("--out-dir", default=os.path.join(os.path.dirname(os.path.abspath(__file__)),
                                                      "..", "..", "MicroDexed-touch", "third-party", "Synth_OB"))
    ap.add_argument("-v", "--verbose", action="store_true", help="list what each program loses")
    args = ap.parse_args()

    names = args.names.split(",") if args.names else []
    banks = []
    for i, path in enumerate(args.banks):
        progs = [p for p in read_fxb(path) if p.get("programName", "").strip().lower() != "default"]
        name = names[i] if i < len(names) else os.path.splitext(os.path.basename(path))[0][-6:]
        if len(name) > 6:
            sys.exit("bank name %r: more than 6 characters" % name)
        banks.append((name, progs, os.path.basename(path)))

    total = sum(len(p) for _, p, _ in banks)
    maxbank = max(len(p) for _, p, _ in banks)
    counts = {}
    rows, cnames, table = [], [], []
    for name, progs, fn in banks:
        table.append((name, len(rows), len(progs)))
        for p in progs:
            vals, unison, lost = translate(p)
            rows.append(vals)
            cnames.append(clean_name(p.get("programName", "Unnamed")))
            if unison > 1:
                counts["unison"] = counts.get("unison", 0) + 1
            for l in lost:
                counts[l] = counts.get(l, 0) + 1
            if args.verbose and lost:
                print("  %s/%s: %s" % (name, cnames[-1], ", ".join(lost)))
    stats = "%d programs in %d banks (%s)." % (
        total, len(banks), ", ".join("%s %d" % (n, c) for n, _, c in table))

    out_h = os.path.join(args.out_dir, "include", "ob_volkov.h")
    out_c = os.path.join(args.out_dir, "src", "ob_volkov.cpp")
    with open(out_h, "w") as f:
        f.write(HEADER_H.format(credit=args.credit, stats=stats, banks=len(banks), total=total,
                                maxbank=maxbank, nparams=len(PARAM_ORDER)))
    with open(out_c, "w") as f:
        f.write(HEADER_C.format(credit=args.credit, stats=stats))
        f.write("const ObBank obVolkovBanks[OB_VOLKOV_BANKS] = {\n")
        for (name, first, count), (_, _, fn) in zip(table, banks):
            f.write('    {"%s", %d, %d},  // %s\n' % (name, first, count, fn))
        f.write("};\n\n")
        f.write("const char obVolkovNames[OB_VOLKOV_PRESETS][OB_VOLKOV_NAME] = {\n")
        for n in cnames:
            f.write('    "%s",\n' % n)
        f.write("};\n\n")
        f.write("const uint16_t obVolkovValues[OB_VOLKOV_PRESETS][OB_PARAM_COUNT] = {\n")
        i = 0
        for name, first, count in table:
            f.write("    // --- %s (%d) ---\n" % (name, count))
            for _ in range(count):
                q = ", ".join(str(int(cround(x * 65535.0))) for x in rows[i])
                f.write("    {%s},  // %s\n" % (q, cnames[i]))
                i += 1
        f.write("};\n")
    print(stats)
    for k in sorted(counts):
        print("  %-28s %d programs" % (k, counts[k]))
    print("written: %s, %s" % (os.path.abspath(out_h), os.path.abspath(out_c)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
