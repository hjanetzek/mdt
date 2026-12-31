#!/usr/bin/env python3
"""useq_ids.py - converts the sequencer files of an MDT SD card to the
instrument numbering of 2026-12-31 (useq.txt's "INSTIDS 2").

Before, this tree numbered its own instruments in upstream MicroDexed-touch's
range: the sequencer code 67 was the LXR Drums' note voice, 68..75 the synth
plugin slots, which upstream uses for its VintageSynthCollection's engines
(67..81). Now ours are 200 (LXR) and 201..208 (the slots), and 67..81 keep
upstream's meaning. MDT converts a file without the INSTIDS line while
loading it (unified_seq_io.cpp: the same rules as here); this tool converts
a card once, so the files say what they are:

  - PERFORMANCE/<n>/useq.txt and its backups useq1.bak .. useq5.bak;
  - a file with an INSTIDS line: left alone (already converted, or saved by
    a newer MDT): the tool is idempotent;
  - a file of upstream's: kept, only the INSTIDS line added. Upstream's
    when it uses a code 76..81, or when its performance has vintage.json and
    neither plugins.json nor lxrdrums.json;
  - else this tree's old numbering: in TRACK and TAPEINS / TAPECFG lines
    with the internal device the instrument, in F lines the value of an FX
    INS (command 26) and the target (255: the track's) 67 -> 200,
    68..75 -> 201..208; the INSTIDS line added after the header.

No other file of a performance holds these ids (engines.json names the
engines, plugins.json and lxrdrums.json hold no instrument codes, the MIDI
file player's channels aren't saved).

  useq_ids.py [--dry-run] [-v] PATH ...
PATH: an SD card's root (a directory with PERFORMANCE/, a mounted card, the
ports' SD directory: --sd), a PERFORMANCE directory or one performance's
directory. --dry-run: report only, write nothing. Exit status 0; 1 on an
error (a file it couldn't read or write).
"""
import argparse, os, re, sys

INSTIDS = 2
FX_INS, TARGET_TRACK, DEV_INTERNAL = 26, 255, 0
BACKUP = re.compile(r"^useq\d+\.bak$", re.I)


def old_to_new(code):
    if code == 67:
        return 200
    if 68 <= code <= 75:
        return 201 + code - 68
    return code


def lower_names(d):
    try:
        return {n.lower(): n for n in os.listdir(d)}
    except OSError:
        return {}


def fields(line):
    return line.split()


def codes_used(lines):
    """the instrument codes the file plays (tracks, TAPE1-4, FX INS, FX targets)"""
    used = set()
    for line in lines:
        f = fields(line)
        if not f:
            continue
        try:
            if f[0] == "TRACK" and len(f) > 4 and int(f[3]) == DEV_INTERNAL:
                used.add(int(f[4]))
            elif f[0] == "TAPEINS" and len(f) > 3 and int(f[2]) == DEV_INTERNAL:
                used.add(int(f[3]))
            elif f[0] == "TAPECFG" and len(f) > 5 and int(f[4]) == DEV_INTERNAL:
                used.add(int(f[5]))
            elif f[0] == "F" and len(f) > 5:
                if int(f[3]) == FX_INS:
                    used.add(int(f[4]))
                if int(f[5]) != TARGET_TRACK:
                    used.add(int(f[5]))
        except ValueError:
            pass
    return used


def is_upstream(lines, perf_dir):
    if any(76 <= c <= 81 for c in codes_used(lines)):
        return True
    names = lower_names(perf_dir)
    return "vintage.json" in names and "plugins.json" not in names and "lxrdrums.json" not in names


def convert_line(line):
    """this tree's old numbering -> the new one: (the line, changed)"""
    f = fields(line)
    if not f:
        return line, False
    idx = []
    try:
        if f[0] == "TRACK" and len(f) > 4 and int(f[3]) == DEV_INTERNAL:
            idx = [4]
        elif f[0] == "TAPEINS" and len(f) > 3 and int(f[2]) == DEV_INTERNAL:
            idx = [3]
        elif f[0] == "TAPECFG" and len(f) > 5 and int(f[4]) == DEV_INTERNAL:
            idx = [5]
        elif f[0] == "F" and len(f) > 5:
            if int(f[3]) == FX_INS:
                idx.append(4)
            if int(f[5]) != TARGET_TRACK:
                idx.append(5)
    except ValueError:
        return line, False
    changed = False
    for i in idx:
        try:
            new = old_to_new(int(f[i]))
        except ValueError:
            continue
        if new != int(f[i]):
            f[i] = str(new)
            changed = True
    if not changed:
        return line, False
    end = line[len(line.rstrip("\r\n")):]
    return " ".join(f) + end, True


def convert_file(path, perf_dir, dry_run, verbose):
    """returns (status, changed lines): 'done' (has INSTIDS), 'upstream', 'converted', 'error'"""
    try:
        with open(path, "r", newline="") as fh:
            lines = fh.readlines()
    except OSError as e:
        print("error: %s: %s" % (path, e), file=sys.stderr)
        return "error", 0
    if not lines or not lines[0].startswith("USEQ "):
        print("error: %s: not a useq file" % path, file=sys.stderr)
        return "error", 0
    if any(fields(l)[:1] == ["INSTIDS"] for l in lines):
        return "done", 0
    nl = "\r\n" if lines[0].endswith("\r\n") else "\n"
    out = [lines[0], "INSTIDS %d%s" % (INSTIDS, nl)]
    changed = 0
    upstream = is_upstream(lines, perf_dir)
    for line in lines[1:]:
        if not upstream:
            new, ch = convert_line(line)
            if ch:
                changed += 1
                if verbose:
                    print("  %s -> %s" % (line.rstrip(), new.rstrip()))
            line = new
        out.append(line)
    if not dry_run:
        tmp = path + ".ids"
        try:
            with open(tmp, "w", newline="") as fh:
                fh.writelines(out)
            os.replace(tmp, path)
        except OSError as e:
            print("error: %s: %s" % (path, e), file=sys.stderr)
            return "error", changed
    return ("upstream" if upstream else "converted"), changed


def performance_dirs(path):
    """the performance directories under PATH (a card, PERFORMANCE/, or one)"""
    names = lower_names(path)
    if "performance" in names and os.path.isdir(os.path.join(path, names["performance"])):
        path = os.path.join(path, names["performance"])
        names = lower_names(path)
    if any(n == "useq.txt" or BACKUP.match(n) for n in names):
        return [path]
    dirs = [os.path.join(path, n) for n in names.values() if n.isdigit() and os.path.isdir(os.path.join(path, n))]
    return sorted(dirs, key=lambda d: int(os.path.basename(d)))


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("paths", nargs="+", metavar="PATH")
    ap.add_argument("-n", "--dry-run", action="store_true", help="report only, write nothing")
    ap.add_argument("-v", "--verbose", action="store_true", help="every changed line")
    a = ap.parse_args()
    counts = {"done": 0, "upstream": 0, "converted": 0, "error": 0}
    for p in a.paths:
        if not os.path.isdir(p):
            print("error: %s: no directory" % p, file=sys.stderr)
            counts["error"] += 1
            continue
        for d in performance_dirs(p):
            for n in sorted(os.listdir(d)):
                if n.lower() != "useq.txt" and not BACKUP.match(n):
                    continue
                f = os.path.join(d, n)
                status, changed = convert_file(f, d, a.dry_run, a.verbose)
                counts[status] += 1
                if status == "done":
                    what = "has INSTIDS, left alone"
                elif status == "upstream":
                    what = "upstream's numbering, kept (INSTIDS added)"
                elif status == "converted":
                    what = "converted, %d line%s changed" % (changed, "" if changed == 1 else "s")
                else:
                    continue
                print("%s%s: %s" % ("(dry run) " if a.dry_run and status != "done" else "", f, what))
    print("%s%d converted, %d upstream's, %d already done, %d errors"
          % ("dry run: " if a.dry_run else "", counts["converted"], counts["upstream"], counts["done"], counts["error"]))
    return 1 if counts["error"] else 0


if __name__ == "__main__":
    sys.exit(main())
