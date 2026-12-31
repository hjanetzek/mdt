#!/usr/bin/env python3
"""An LXR project (patterns, song, kit) as an MDT performance (LXR_DRUMS) of
MDT 2.0.13's unified sequencer.

  lxr2mdt.py PROJDIR [--pattern N ...|--song N] [--kit N] [--name NAME] --perf NUM
             [--template DIR] [--out DIR] [--sd DIR] [--image IMG] [--pi] [-v]
  lxr2mdt.py PROJDIR ... --fill FIRST LAST [--only A B] [--sd DIR] [--image IMG] [--pi]

PROJDIR is an LXR (OpenElixir-02) project folder (PROJxx: NN-*.PAT, NN-*.SND,
NN-*.SNG, GLO.CFG). The performance is a copy of the template performance
(default: MicroDexed-touch/addon/SD/PERFORMANCE/0) without the old
sequencers' files, with these written:
  useq.txt         the unified sequencer's project (tracks, song rows,
                   chains, patterns, tempo)
  sequencer.json   the name and the MIDI channels (LXR DRUMS / LXR NOTE off)
  lxrdrums.json    the kit (the LXR Drums' sound parameters, engines, name)
  --pattern N ...  these LXR patterns (0-63) one after the other (default 0)
  --song N         the LXR song N (its pattern list)
  --kit N          the kit (default: the first pattern's kit)
  --name NAME      the performance's name (default: "LXR " and the pattern's,
                   song's or project's name)
  --out DIR        write the performance to DIR (default: a temp dir)
  --sd DIR         copy it into an SD card directory (the desktop build's,
                   mdt --sd DIR) as /PERFORMANCE/NUM
  --image IMG      copy it into an SD image as /PERFORMANCE/NUM (mtools)
  --pi             copy it to the Pi's card (TFTP, sdupdate=1)
  --fill F L       performances F..L from the projects' patterns: each
                   pattern alone (with its own kit), then each project's
                   patterns in order, as many per performance as fit
  --only A B       with --fill: only the performances A..B of it (part of a
                   collection again, the numbering as with the whole)

Mapping: LXR track 1-7 = MDT track 1-7 (SONG tracks playing the drums:
the drum table's "LXR 1".."LXR 6 B", notes 108-114). An LXR pattern is a
song row: per track a chain of one pattern with the track's steps (unrolled
to the LXR pattern's bars; identical ones shared), velocity and probability
per step. What MDT has no place for is reported (-v: per step);
LXR_PATTERN_CONVERTER.md (port/) lists it with the ways to add it.
"""
import argparse, glob, json, os, re, shutil, subprocess, sys, tempfile

import devkit

TRACKS = 7          # LXR tracks
STEPS = 64          # LXR steps per track (4 bars of 16)
LXR_NOTE = 108      # the drum table's "LXR 1" (MIDI_C8); track t: 108 + t
LXR_DEFAULT_NOTE = 60   # SEQ_DEFAULT_NOTE: a voice at its tuned pitch
NO_AUTOMATION = 255
SONG_END, SONG_LOOP = 64, 65
KIT_SIZE = 247
# MDT's unified sequencer (sequencer/unified_seq_config.h, _types.h)
USEQ_TRACKS = 24
MDT_PATTERNS = 100      # USEQ_USER_PATTERNS: the SONG patterns 0..99
SONG_ROWS = 255         # USEQ_SONG_ROWS
NONE = 255              # USEQ_NONE: no chain / pattern
TICKS_PER_STEP = 24     # USEQ_TICKS_PER_STEP: a note one step long
TRACK_PATTERN, DEV_INTERNAL, INS_DRUM, Q_16, VIEW_DRUM = 0, 0, 0, 4, 0
# useq.txt's instrument numbering (unified_seq_io.h: LXR 200, the plugin
# slots 201..208, upstream's VintageSynthCollection 67..81); the LXR's drums
# are drum table entries (INS_DRUM), the note voice would be INS_LXRDRUMS
INSTIDS, INS_LXRDRUMS = 2, 200
MIDI_CHANNEL_OFF = 17
# the old sequencers' files (MDT 2.0.1 .. 2.0.5; 2.0.13 imports them when a
# performance has no useq.txt) and the LXR kit's old name: not copied from
# the template, removed where a performance is installed
OLD_FILES = {"patterns.json", "velocity.json", "fx_inst.json", "fx_cmd.json", "fx_val.json", "chain.json",
             "transp.json", "song.json", "song_arranger.json", "liveseq.json", "synthdrums.json"}
OLD_FILE_PATTERN = r"(liveseq_|gridsng)"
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
    """the unified sequencer's patterns of the LXR patterns: per LXR pattern
    and track one pattern (the track unrolled to the LXR pattern's bars),
    identical ones shared; chain c plays pattern c"""
    def __init__(self, verbose):
        self.verbose = verbose
        self.patterns = []      # (length, notes): notes = ((step, note, velocity, chance), ...)
        self.missing = {}       # what MDT has no place for: count

    def note(self, what, detail=None):
        self.missing[what] = self.missing.get(what, 0) + 1
        if self.verbose and detail:
            print("  %s: %s" % (what, detail))

    def mdt_pattern(self, length, notes):
        key = (length, tuple(notes))
        if key in self.patterns:
            return self.patterns.index(key)
        self.patterns.append(key)
        return len(self.patterns) - 1

    def convert_pattern(self, nr, pat):
        """the MDT patterns (per track, None: silent) of an LXR pattern and
        its length in steps (the longest track rounded up to whole bars)"""
        length = min(STEPS, (max(pat["lengths"]) + 15) // 16 * 16)
        if len(set(pat["lengths"])) > 1:
            self.note("differing track lengths (polymeter: unrolled to the pattern's bars, restarting with them)",
                      "pattern %d: %s, %d steps" % (nr, pat["lengths"], length))
        if pat["shuffle"]:
            self.note("shuffle", "pattern %d: %d" % (nr, pat["shuffle"]))
        tracks = []
        for t in range(TRACKS):
            notes = []
            for s in range(length):
                i = s % pat["lengths"][t]
                if not pat["main"][t][i // 16] >> (i % 16) & 1:
                    continue
                vol, prob, note, p1n, p1v, p2n, p2v = pat["steps"][t][i]
                # probability (percent; 100 and above: always): the note's chance (0: always)
                notes.append((s, LXR_NOTE + t, max(1, vol & 0x7F), prob if 0 < prob < 100 else 0))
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
            tracks.append(self.mdt_pattern(length, notes) if notes else None)
        return tracks, length


class TooBig(Exception):
    pass


def project_name(proj):
    """PRJ.NFO's name, else the folder's"""
    for f in os.listdir(proj):
        if f.upper() == "PRJ.NFO":
            name = name8(open(os.path.join(proj, f), "rb").read())
            if name:
                return name
    return os.path.basename(os.path.normpath(proj))


def useq_text(conv, rows, bpm):
    """the unified sequencer's project file (useq.txt, MDT unified_seq_io.cpp
    useq_write()): rows = per song row the 7 tracks' chains (None: silent).
    What isn't written has the loader's defaults (clearAll(): the other
    tracks, no song parts, no loop range: the song repeats)"""
    lines = ["USEQ 2", "INSTIDS %d" % INSTIDS, "SAVENO 0", "BPM %d" % (bpm * 10), "CLOCK 0", "LOOP %d %d" % (NONE, NONE), "ARRANGER 0 0"]
    # TRACK n mode device instrument channel quantize velocity swing transpose
    # layerMute flags harmonize, arp: enabled mode rate octaves gate steps
    # maxNotes euclid euclidOffs velocity octShift latch noteRepeat freerun
    # swing fade, chordVoices: SONG tracks (pattern mode) playing the drums
    for t in range(TRACKS):
        lines.append("TRACK %d %d %d %d %d %d 0 0 0 0 0 0 0 0 %d 1 50 0 0 0 0 0 0 0 0 0 0 1 0"
                     % (t, TRACK_PATTERN, DEV_INTERNAL, INS_DRUM, t + 1, Q_16, Q_16))
    for r, cells in enumerate(rows):
        lines.append("ROW %d " % r + " ".join(str(NONE if c is None else c)
                                               for c in list(cells) + [None] * (USEQ_TRACKS - len(cells))))
    for p in range(len(conv.patterns)):
        lines.append("CHAIN %d 1 %d 0 15 0" % (p, p))      # slot: pattern, transpose, layers, repeats
    for p, (length, notes) in enumerate(conv.patterns):
        lines.append("PAT %d %d %d 100 0 0 0" % (p, length, VIEW_DRUM))   # length, view, chance, vel. var., colour, flags
        for step, note, vel, chance in notes:
            lines.append("N %d 0 %d %d %d 0 %d" % (step, note, vel, TICKS_PER_STEP, chance))   # step tick note vel len flags aux
    lines.append("END")
    return "\n".join(lines) + "\n"


def convert(proj, order, out, template, kit=None, title=None, loop=False, verbose=False, prefix="LXR "):
    """the LXR patterns order (song rows) of proj as a performance in out;
    returns a summary line and what wasn't converted. TooBig: it doesn't fit"""
    pats = {}
    for nr in order:
        if nr not in pats:
            path = project_file(proj, nr, "PAT")
            if not path:
                raise ValueError("no pattern %d in %s" % (nr, proj))
            pats[nr] = read_pattern(path)

    conv = Converter(verbose)
    converted = {nr: conv.convert_pattern(nr, pats[nr]) for nr in pats}
    rows = []
    for nr in order:
        tracks, length = converted[nr]
        if not any(t is not None for t in tracks):
            # a silent LXR pattern: an empty pattern on track 1 keeps its time
            # (an empty song row ends the song)
            tracks = [conv.mdt_pattern(length, [])] + tracks[1:]
        rows.append(tracks)
    if len(rows) > SONG_ROWS:
        raise TooBig("%d song rows, MDT has %d" % (len(rows), SONG_ROWS))
    if len(conv.patterns) > MDT_PATTERNS:
        raise TooBig("needs %d patterns, MDT has %d: convert fewer LXR patterns" % (len(conv.patterns), MDT_PATTERNS))

    # the kit: one per performance
    kit_nr = kit if kit is not None else pats[order[0]]["kit"]
    other_kits = sorted({pats[nr]["kit"] for nr in pats} - {kit_nr})
    if other_kits:
        conv.note("kits of further patterns (one kit per performance): %s" % other_kits)
    kit_path = project_file(proj, kit_nr, "SND")
    if not kit_path:
        raise ValueError("no kit %d in %s" % (kit_nr, proj))
    kit_name, kit_params, kit_engines = read_kit(kit_path)

    # the performance: the template's instruments, effects and mixer; the
    # sequencer (useq.txt), sequencer.json and the kit written
    os.makedirs(out, exist_ok=True)
    for f in os.listdir(out):
        if f.endswith(".json") or f == "useq.txt":
            os.remove(os.path.join(out, f))
    for f in os.listdir(template):
        if f.endswith(".json") and f not in OLD_FILES and not re.match(OLD_FILE_PATTERN, f):
            shutil.copy(os.path.join(template, f), os.path.join(out, f))

    bpm = read_bpm(proj)
    with open(os.path.join(out, "useq.txt"), "w") as f:
        f.write(useq_text(conv, rows, bpm))

    if title is None:
        title = project_name(proj)
        if len(order) == 1 and pats[order[0]]["name"]:
            title = pats[order[0]]["name"]
    name = (prefix + title)[:23]
    try:
        old = json.load(open(os.path.join(template, "sequencer.json")))
    except (OSError, ValueError):
        old = {}
    # as MDT 2.0.13 saves it (the rest of the old sequencer.json is the old
    # sequencers'); the channels written, else the previous performance's stay
    seq = {"seq_name": [ord(c) if 32 <= ord(c) < 127 else 95 for c in name] + [0] * (24 - len(name)),
           "drum_midi_channel": old.get("drum_midi_channel", 10),
           "slices_midi_channel": old.get("slices_midi_channel", 11),
           "synth_drums_midi_channel": old.get("synth_drums_midi_channel", MIDI_CHANNEL_OFF),
           "lxr_drums_midi_channel": MIDI_CHANNEL_OFF,    # LXR DRUMS / LXR NOTE: off (MDT's default; the
           "lxr_note_midi_channel": MIDI_CHANNEL_OFF}     # sequencer plays the drums as drum table entries)
    write_json(os.path.join(out, "sequencer.json"), seq)

    lxr = {"name": kit_name, "kit": kit_params, "note_voice": 0, "morph_kit": -1, "morph_bank": "",
           "morph": 0, "reverb": 0, "delay1": 0, "delay2": 0, "volume": [100, 100], "level": 100}
    if kit_engines:
        lxr["engines"] = kit_engines
    write_json(os.path.join(out, "lxrdrums.json"), lxr)

    summary = ("%s: %d song row%s, %d MDT patterns, kit %d %s, %d BPM"
               % (name, len(rows), "" if len(rows) == 1 else "s", len(conv.patterns), kit_nr, kit_name, bpm))
    if loop:
        summary += " (song loop: MDT's song repeats anyway)"
    elif len(order) > 1:
        conv.note("song end (MDT's song repeats)")
    return summary, conv.missing


def write_json(path, data):
    with open(path, "w") as f:
        json.dump(data, f, indent=1)


def performance_files(out):
    return sorted(f for f in os.listdir(out) if f.endswith(".json") or f == "useq.txt")


def install(out, perf, image=None, pi=False, sd=None):
    """the performance in out as /PERFORMANCE/perf on an SD card directory, an
    SD image and/or the Pi's card; the old sequencers' files and backups of a
    performance there before are removed (they would stay importable)"""
    files = performance_files(out)
    dest = "PERFORMANCE/%d" % perf
    stale = sorted(OLD_FILES | {"useq%d.bak" % i for i in range(1, 6)})
    if sd:
        target = os.path.join(sd, dest)
        os.makedirs(target, exist_ok=True)
        for f in stale:
            if os.path.exists(os.path.join(target, f)):
                os.remove(os.path.join(target, f))
        for f in files:
            shutil.copyfile(os.path.join(out, f), os.path.join(target, f))
    if image:
        subprocess.run(["mmd", "-D", "s", "-i", image, "::/" + dest], stderr=subprocess.DEVNULL)
        subprocess.run(["mdel", "-i", image] + ["::/%s/%s" % (dest, f) for f in stale],
                       stderr=subprocess.DEVNULL, stdout=subprocess.DEVNULL)
        subprocess.run(["mcopy", "-o", "-i", image] + [os.path.join(out, f) for f in files] + ["::/" + dest + "/"],
                       check=True)
    if pi:
        from lxrkits import control
        host = devkit.pi_host()
        control("sdmkdir PERFORMANCE")
        control("sdmkdir " + dest)
        for f in stale:   # "error 4": not there
            subprocess.run([sys.executable, os.path.join(os.path.dirname(os.path.abspath(__file__)), "mdtctl.py"),
                            "sdrm %s/%s" % (dest, f)], capture_output=True)
        for f in files:   # one transfer at a time (the Pi's TFTP server)
            subprocess.run(["curl", "-sS", "--fail", "--max-time", "30", "-T", os.path.join(out, f),
                            "tftp://%s/%s/%s.new" % (host, dest, f)], check=True)
            control("sdmv %s/%s.new %s/%s" % (dest, f, dest, f))


def fill(projects, first, last, template, workdir, image, pi, only=None, sd=None):
    """performances first..last from the projects' patterns: each pattern on
    its own (with its kit), then each project's patterns in order, as many
    per performance as fit (identical patterns of several projects once);
    only (A, B): of these only the performances A..B"""
    seen, perf, jobs = set(), first, []
    for proj in projects:
        prj = project_name(proj)
        nrs = []
        for nr in range(64):
            path = project_file(proj, nr, "PAT")
            if not path:
                continue
            pat = read_pattern(path)
            data = open(path, "rb").read()[8:]
            if not any(any(bar) for bar in pat["main"]) or data in seen:
                continue  # empty, or another project's already
            seen.add(data)
            nrs.append(nr)
        # names: the load page shows about 11 characters
        jobs += [(proj, [nr], "%s %02d" % (prj[:6], nr)) for nr in nrs]
        group = []
        for nr in nrs + [None]:
            if nr is not None:
                try:
                    convert(proj, group + [nr], os.path.join(workdir, "probe"), template)
                    group.append(nr)
                    continue
                except TooBig:
                    pass
            if len(group) > 1:
                jobs.append((proj, group, "%s %02d-%02d" % (prj[:6], group[0], group[-1])))
            group = [nr] if nr is not None else []
    for proj, order, title in jobs:
        if perf > last:
            print("no slot left for: %s" % title)
            continue
        if only is None or only[0] <= perf <= only[1]:
            out = os.path.join(workdir, str(perf))
            summary, missing = convert(proj, order, out, template, title=title, prefix="")
            install(out, perf, image, pi, sd)
            print("%2d %s" % (perf, summary))
        perf += 1


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("project", nargs="+")
    group = ap.add_mutually_exclusive_group()
    group.add_argument("--pattern", type=int, nargs="+")
    group.add_argument("--song", type=int)
    group.add_argument("--fill", type=int, nargs=2, metavar=("FIRST", "LAST"))
    ap.add_argument("--only", type=int, nargs=2, metavar=("A", "B"))
    ap.add_argument("--kit", type=int)
    ap.add_argument("--name")
    ap.add_argument("--perf", type=int)
    ap.add_argument("--template", default=os.path.join(MDT_DIR, "addon", "SD", "PERFORMANCE", "0"))
    ap.add_argument("--out")
    ap.add_argument("--sd")
    ap.add_argument("--image")
    ap.add_argument("--pi", action="store_true")
    ap.add_argument("-v", "--verbose", action="store_true")
    args = ap.parse_args()
    template = os.path.abspath(args.template)  # the template may be one of the performances written

    if args.fill:
        first, last = args.fill
        if not 0 <= first <= last <= 99:
            sys.exit("--fill: 0 <= FIRST <= LAST <= 99")
        fill(args.project, first, last, template, args.out or tempfile.mkdtemp(prefix="lxr2mdt-"),
             args.image, args.pi, args.only, args.sd)
        return

    if len(args.project) != 1:
        sys.exit("one project (several: --fill)")
    proj = args.project[0]
    if args.perf is None or not 0 <= args.perf <= 99:
        sys.exit("--perf: 0..99")

    # what to play
    title, loop = None, False
    if args.song is not None:
        path = project_file(proj, args.song, "SNG")
        if not path:
            sys.exit("no song %d in %s" % (args.song, proj))
        song_name, order, loop = read_song(path)
        title = song_name or None
    else:
        order = args.pattern or [0]
    if not order:
        sys.exit("nothing to convert (an empty song)")

    if args.only and not args.fill:
        sys.exit("--only: with --fill")
    out = args.out or tempfile.mkdtemp(prefix="lxr2mdt-")
    try:
        summary, missing = convert(proj, order, out, template, args.kit, args.name or title, loop, args.verbose,
                                   "" if args.name else "LXR ")
    except (TooBig, ValueError) as e:
        sys.exit(str(e))
    print("%s -> performance %d" % (summary, args.perf))
    for what, count in sorted(missing.items()):
        print("  not converted: %s (%d)" % (what, count))
    install(out, args.perf, args.image, args.pi, args.sd)
    if args.sd:
        print("copied to %s/PERFORMANCE/%d" % (args.sd, args.perf))
    if args.image:
        print("copied to %s:/PERFORMANCE/%d" % (args.image, args.perf))
    if args.pi:
        print("copied to the Pi's card (%s:/PERFORMANCE/%d)" % (devkit.pi_host(), args.perf))
    if not args.out:
        print("performance in", out)


if __name__ == "__main__":
    main()
