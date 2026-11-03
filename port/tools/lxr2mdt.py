#!/usr/bin/env python3
"""An LXR project (patterns, song, kit) as an MDT performance (LXR_DRUMS).

  lxr2mdt.py PROJDIR [--pattern N ...|--song N] [--kit N] --perf NUM
             [--template DIR] [--out DIR] [--image IMG] [--pi] [-v]

PROJDIR is an LXR (OpenElixir-02) project folder (PROJxx: NN-*.PAT, NN-*.SND,
NN-*.SNG, GLO.CFG). The performance is a copy of the template performance
(default: MicroDexed-touch/addon/SD/PERFORMANCE/0) with these files replaced:
  patterns.json, velocity.json, fx_inst/fx_cmd/fx_val.json (empty),
  chain.json, transp.json, song.json, sequencer.json (tempo, tracks, chance,
  name), synthdrums.json (the kit).
  --pattern N ...  these LXR patterns (0-63) one after the other (default 0)
  --song N         the LXR song N (its pattern list)
  --kit N          the kit (default: the first pattern's kit)
  --out DIR        write the performance to DIR (default: a temp dir)
  --image IMG      copy it into an SD image as /PERFORMANCE/NUM (mtools)
  --pi             copy it to the Pi's card (TFTP, sdupdate=1)

Mapping: LXR track 1-7 = MDT track 1-7 (drum tracks playing the drum table's
"Synth 1".."Synth 6 B", notes 108-114), MDT track 8 empty. An LXR pattern
(up to 4 bars of 16 steps) is a song position: per track a chain of 16 step
MDT patterns, one per bar (identical bars share a pattern). What MDT has no
place for is reported (-v: per step); LXR_PATTERN_CONVERTER.md (port/) lists
it with the ways to add it.
"""
import argparse, glob, json, os, re, shutil, subprocess, sys, tempfile

import devkit

TRACKS = 7          # LXR tracks
STEPS = 64          # LXR steps per track (4 bars of 16)
MDT_TRACKS = 8
MDT_PATTERNS = 32   # NUM_SEQ_PATTERN
MDT_CHAINS = 32     # NUM_CHAINS
SONG_LENGTH = 64
EMPTY = 99          # song, chain: no entry
SYNTH_NOTE = 108    # the drum table's "Synth 1" (MIDI_C8); track t: 108 + t
LXR_DEFAULT_NOTE = 60   # SEQ_DEFAULT_NOTE: a voice at its tuned pitch
NO_AUTOMATION = 255
SONG_END, SONG_LOOP = 64, 65
KIT_SIZE = 247
MDT_DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "MicroDexed-touch")


def project_file(proj, nr, ext):
    """NN-*.EXT of the project (the LXR's file naming), None if there is none"""
    for f in sorted(os.listdir(proj)):
        if re.match(r"%02d-.*\.%s$" % (nr, ext), f, re.I):
            return os.path.join(proj, f)
    return None


def name8(data):
    return data[:8].split(b"\0")[0].decode("latin1").strip()


def read_pattern(path):
    """an LXR pattern file (OpenElixir-02 preset_readPatternData()): V1 (no
    tag), V2 (kit nr), V3 (step timing: flam, shift)"""
    d = open(path, "rb").read()
    if d[8:12] == b"PatV":
        version, o = int(d[12:14]), 14
    else:
        version, o = 1, 8
    steps, timing = [], []
    for t in range(TRACKS):
        steps.append([d[o + i * 7:o + i * 7 + 7] for i in range(STEPS)])  # volume, prob, note, p1nr, p1val, p2nr, p2val
        o += STEPS * 7
        if version > 2:
            timing.append(d[o:o + STEPS])
            o += STEPS
        else:
            timing.append(bytes([0x70] * STEPS))   # flam 0, shift 7 (none)
    main = [[int.from_bytes(d[o + (t * 4 + b) * 2:o + (t * 4 + b) * 2 + 2], "little") for b in range(4)]
            for t in range(TRACKS)]
    o += TRACKS * 4 * 2
    shuffle = d[o]
    lengths = [x if 1 <= x <= STEPS else 16 for x in d[o + 1:o + 1 + TRACKS]]
    kit = d[o + 1 + TRACKS] if version > 1 and len(d) > o + 1 + TRACKS else 0
    return dict(name=name8(d), version=version, steps=steps, timing=timing, main=main,
                shuffle=shuffle, lengths=lengths, kit=kit)


def read_song(path):
    d = open(path, "rb").read()
    patterns, loop = [], False
    for x in d[8:8 + 64]:
        if x == SONG_END:
            break
        if x == SONG_LOOP:
            loop = True
            break
        patterns.append(x)
    return name8(d), patterns, loop


def read_kit(path):
    """name, the 247 sound parameters, the engines (OpenElixir-02's block "OE02")"""
    d = open(path, "rb").read()
    params = list(d[8:8 + KIT_SIZE]) + [0] * max(0, KIT_SIZE - len(d[8:]))
    engines = None
    block = d[8 + KIT_SIZE:]
    if len(block) >= 11 and block[:4] == b"OE02" and block[4] >= 6:
        engines = [e if e < 4 else s for s, e in zip((0, 0, 0, 1, 2, 3), block[5:11])]
    return name8(d), params, engines


def read_bpm(proj):
    """the tempo: GLO.CFG (the globals from PAR_BEGINNING_OF_GLOBALS, PAR_BPM first)"""
    path = os.path.join(proj, "GLO.CFG")
    for f in os.listdir(proj):
        if f.upper() == "GLO.CFG":
            path = os.path.join(proj, f)
    if os.path.exists(path):
        d = open(path, "rb").read()
        if d and 20 <= d[0] <= 250:
            return d[0]
    return 120


class Converter:
    def __init__(self, verbose):
        self.verbose = verbose
        self.patterns = []      # MDT patterns: (notes[16], vels[16], chance)
        self.chains = []        # MDT chains: [pattern, ...]
        self.missing = {}       # what MDT has no place for: count

    def note(self, what, detail=None):
        self.missing[what] = self.missing.get(what, 0) + 1
        if self.verbose and detail:
            print("  %s: %s" % (what, detail))

    def mdt_pattern(self, notes, vels, chance):
        key = (tuple(notes), tuple(vels), chance)
        if key in self.patterns:
            return self.patterns.index(key)
        self.patterns.append(key)
        return len(self.patterns) - 1

    def mdt_chain(self, patterns):
        if patterns in self.chains:
            return self.chains.index(patterns)
        self.chains.append(patterns)
        return len(self.chains) - 1

    def convert_pattern(self, nr, pat):
        """the chains (per track, None: silent) of an LXR pattern"""
        length = min(STEPS, (max(pat["lengths"]) + 15) // 16 * 16)
        if len(set(pat["lengths"])) > 1:
            self.note("differing track lengths (polymeter: unrolled to the pattern's bars, restarting with them)",
                      "pattern %d: %s, %d steps" % (nr, pat["lengths"], length))
        if pat["shuffle"]:
            self.note("shuffle", "pattern %d: %d" % (nr, pat["shuffle"]))
        chains = []
        for t in range(TRACKS):
            bars, any_note = [], False
            for bar in range(length // 16):
                notes, vels, probs = [0] * 16, [0] * 16, set()
                for s in range(16):
                    i = (bar * 16 + s) % pat["lengths"][t]
                    if not pat["main"][t][i // 16] >> (i % 16) & 1:
                        continue
                    vol, prob, note, p1n, p1v, p2n, p2v = pat["steps"][t][i]
                    notes[s], vels[s] = SYNTH_NOTE + t, max(1, vol & 0x7F)
                    probs.add(min(prob, 100))
                    where = "pattern %d track %d step %d" % (nr, t + 1, i + 1)
                    if note != LXR_DEFAULT_NOTE:
                        self.note("step notes (the voice's pitch per step)", "%s: note %d" % (where, note))
                    if p1n != NO_AUTOMATION or p2n != NO_AUTOMATION:
                        self.note("parameter locks (step automation)",
                                  "%s: %s" % (where, [(n, v) for n, v in ((p1n, p1v), (p2n, p2v)) if n != NO_AUTOMATION]))
                    timing = pat["timing"][t][i]
                    if timing & 0x0F:
                        self.note("flams (step rolls)", "%s: flam %d" % (where, timing & 0x0F))
                    if timing >> 4 != 7:
                        self.note("step shift (micro timing)", "%s: shift %d" % (where, (timing >> 4) - 7))
                # probability: MDT has a chance per pattern (each step of it)
                chance = 100
                if probs and probs != {100}:
                    if len(probs) == 1:
                        chance = probs.pop()
                    else:
                        self.note("step probabilities (differing within a bar: played always)",
                                  "pattern %d track %d bar %d: %s" % (nr, t + 1, bar + 1, sorted(probs)))
                any_note |= any(notes)
                bars.append(self.mdt_pattern(notes, vels, chance))
            chains.append(self.mdt_chain(bars) if any_note else None)
        return chains


def write_json(path, data):
    with open(path, "w") as f:
        json.dump(data, f, indent=1)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("project")
    group = ap.add_mutually_exclusive_group()
    group.add_argument("--pattern", type=int, nargs="+")
    group.add_argument("--song", type=int)
    ap.add_argument("--kit", type=int)
    ap.add_argument("--perf", type=int, required=True)
    ap.add_argument("--template", default=os.path.join(MDT_DIR, "addon", "SD", "PERFORMANCE", "0"))
    ap.add_argument("--out")
    ap.add_argument("--image")
    ap.add_argument("--pi", action="store_true")
    ap.add_argument("-v", "--verbose", action="store_true")
    args = ap.parse_args()
    proj = args.project
    if not 0 <= args.perf <= 99:
        sys.exit("--perf: 0..99")

    # what to play
    title = os.path.basename(os.path.normpath(proj))
    loop = False
    if args.song is not None:
        path = project_file(proj, args.song, "SNG")
        if not path:
            sys.exit("no song %d in %s" % (args.song, proj))
        song_name, order, loop = read_song(path)
        title = song_name or title
    else:
        order = args.pattern or [0]
    if not order:
        sys.exit("nothing to convert (an empty song)")
    pats = {}
    for nr in order:
        if nr not in pats:
            path = project_file(proj, nr, "PAT")
            if not path:
                sys.exit("no pattern %d in %s" % (nr, proj))
            pats[nr] = read_pattern(path)
    if args.song is None and len(order) == 1:
        title = pats[order[0]]["name"] or title

    conv = Converter(args.verbose)
    chains_of = {nr: conv.convert_pattern(nr, pats[nr]) for nr in pats}
    if len(order) > SONG_LENGTH:
        sys.exit("%d song positions, MDT has %d" % (len(order), SONG_LENGTH))
    if len(conv.patterns) > MDT_PATTERNS or len(conv.chains) > MDT_CHAINS:
        sys.exit("needs %d patterns and %d chains, MDT has %d and %d: convert fewer LXR patterns"
                 % (len(conv.patterns), len(conv.chains), MDT_PATTERNS, MDT_CHAINS))
    if loop:
        conv.note("song loop (MDT's song starts again at its end anyway)")

    # the kit: one per performance
    kit_nr = args.kit if args.kit is not None else pats[order[0]]["kit"]
    other_kits = sorted({pats[nr]["kit"] for nr in pats} - {kit_nr})
    if other_kits:
        conv.note("kits of further patterns (one kit per performance): %s" % other_kits)
    kit_path = project_file(proj, kit_nr, "SND")
    if not kit_path:
        sys.exit("no kit %d in %s" % (kit_nr, proj))
    kit_name, kit_params, kit_engines = read_kit(kit_path)

    # the performance: the template's files, the sequencer's replaced
    out = args.out or tempfile.mkdtemp(prefix="lxr2mdt-")
    os.makedirs(out, exist_ok=True)
    for f in os.listdir(args.template):
        if f.endswith(".json"):
            shutil.copy(os.path.join(args.template, f), os.path.join(out, f))

    notes = [[0] * 16 for _ in range(MDT_PATTERNS)]
    vels = [[0] * 16 for _ in range(MDT_PATTERNS)]
    chance = [100] * MDT_PATTERNS
    for i, (n, v, c) in enumerate(conv.patterns):
        notes[i], vels[i], chance[i] = list(n), list(v), c
    write_json(os.path.join(out, "patterns.json"), {"seq_data": sum(notes, [])})
    write_json(os.path.join(out, "velocity.json"), {"seq_velocity": sum(vels, [])})
    for name, fill in (("fx_inst", "FF"), ("fx_cmd", "00"), ("fx_val", "00")):
        write_json(os.path.join(out, name + ".json"), {"fx": fill * (MDT_PATTERNS * 16)})

    chain = [[EMPTY] * 16 for _ in range(MDT_CHAINS)]
    for i, c in enumerate(conv.chains):
        chain[i][:len(c)] = c
    write_json(os.path.join(out, "chain.json"), {"c": sum(chain, [])})
    write_json(os.path.join(out, "transp.json"), {"t": [0] * (MDT_CHAINS * 16)})
    song = [[EMPTY] * SONG_LENGTH for _ in range(MDT_TRACKS)]
    for pos, nr in enumerate(order):
        for t, c in enumerate(chains_of[nr]):
            song[t][pos] = EMPTY if c is None else c
    write_json(os.path.join(out, "song.json"), {"s": sum(song, [])})

    seq = json.load(open(os.path.join(out, "sequencer.json")))
    bpm = read_bpm(proj)
    seq["seq_bpm"] = bpm
    seq["seq_tempo_ms"] = 60000000 // bpm // 4
    seq["pattern_len_dec"] = 0
    seq["track_type"] = [0] * MDT_TRACKS                # drum tracks
    seq["content_type"] = [0] * MDT_PATTERNS            # drum patterns
    seq["chance"] = chance
    seq["vel_variation"] = [0] * MDT_PATTERNS
    name = ("LXR " + title)[:23]
    seq["seq_name"] = [ord(c) if 32 <= ord(c) < 127 else 95 for c in name] + [0] * (24 - len(name))
    write_json(os.path.join(out, "sequencer.json"), seq)

    synth = {"name": kit_name, "kit": kit_params, "note_voice": 0, "morph_kit": -1, "morph_bank": "",
             "morph": 0, "reverb": 0, "delay1": 0, "delay2": 0}
    if kit_engines:
        synth["engines"] = kit_engines
    write_json(os.path.join(out, "synthdrums.json"), synth)

    print("%s: %d song position%s, %d MDT patterns, %d chains, kit %d %s, %d BPM -> performance %d (%s)"
          % (title, len(order), "" if len(order) == 1 else "s", len(conv.patterns), len(conv.chains),
             kit_nr, kit_name, bpm, args.perf, name))
    for what, count in sorted(conv.missing.items()):
        print("  not converted: %s (%d)" % (what, count))

    files = sorted(f for f in os.listdir(out) if f.endswith(".json"))
    dest = "PERFORMANCE/%d" % args.perf
    if args.image:
        subprocess.run(["mmd", "-D", "s", "-i", args.image, "::/" + dest], stderr=subprocess.DEVNULL)
        subprocess.run(["mcopy", "-o", "-i", args.image] + [os.path.join(out, f) for f in files] + ["::/" + dest + "/"],
                       check=True)
        print("copied to %s:/%s" % (args.image, dest))
    if args.pi:
        from synthkits import control
        host = devkit.pi_host()
        control("sdmkdir PERFORMANCE")
        control("sdmkdir " + dest)
        for f in files:
            subprocess.run(["curl", "-sS", "--fail", "--max-time", "30", "-T", os.path.join(out, f),
                            "tftp://%s/%s/%s.new" % (host, dest, f)], check=True)
            control("sdmv %s/%s.new %s/%s" % (dest, f, dest, f))
        print("copied to the Pi's card (%s:/%s)" % (host, dest))
    if not args.out:
        print("performance in", out)


if __name__ == "__main__":
    main()
