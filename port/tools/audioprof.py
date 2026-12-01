#!/usr/bin/env python3
"""Groups an "audioprof dump" of the host build (host/core/hostaudioprof.cpp)
by MDT instrument and effect and estimates what rendering the graph on
several threads would gain.

  tools/audioprof.py [--threads 2,3,4] [--sync-us 10,30] [--blocks-per-period 3.75]
                     [--scale LABEL=FACTOR ...] LABEL=DUMP ...

  e.g. (MDT running, control port 5000):
    tools/mdtctl.py --host 127.0.0.1 "audioprof start 480 48000"   # JACK-like periods
    ... (play) ...
    tools/mdtctl.py --host 127.0.0.1 "audioprof stop" "audioprof dump /tmp/play.txt"
    tools/audioprof.py idle=/tmp/idle.txt playing=/tmp/play.txt

The groups: the instruments' subgraphs (up to the shared mixers: master,
sidechain, reverb and delay sends) are "parallel" tasks (one thread each,
independent of each other within a block); the shared mixers, the reverb,
the delays, the multiband compressor, the outputs are "serial". The
estimate per thread count: serial + the makespan of the parallel tasks on N
threads (longest first, per block) + 2 handoffs (fork, join) per block.
--scale LABEL=FACTOR scales a state's times to another CPU (e.g. the ratio
measured / desktop period load) for the expected numbers there.
"""
import argparse
import re
import sys

# (pattern on the object's name without "*", group, parallel task or None: serial)
# {1}: the first group of the pattern + 1 (instance numbers from 1)
RULES = [
    (r"MicroDexed\[(\d)\]", "Dexed {1}", "Dexed {1}"),
    (r"microdexed_peak_(\d)", "Dexed {1}", "Dexed {1}"),
    (r"dexed_mono2stereo\[(\d)\]", "Dexed {1}", "Dexed {1}"),
    (r"(?:chorus_modulator|dexed_chorus|dexed_chorus_mixer_[lr])\[(\d)\]", "Dexed chorus (per instance)", "Dexed {1}"),
    (r"ep|ep_peak_[lr]|ep_stereo_panorama", "ePiano", "ePiano"),
    (r"ep_chorus_modulator|ep_modchorus_filter|ep_modchorus|ep_chorus_mixer_[lr]", "ePiano chorus", "ePiano"),
    (r"microsynth_\w+\[(\d)\]", "MicroSynth {1}", "MicroSynth"),
    (r"microsynth_peak_\w+_(\d)", "MicroSynth {1}", "MicroSynth"),
    (r"microsynth_main_mixer_[lr]|microsynth_mixer_reverb", "MicroSynth bus mixers", "MicroSynth"),
    (r"synthBraids\[\d+\]|braids_envelope\[\d+\]|braids_filter\[\d+\]|braids_mixer_filter\[\d+\]",
     "Braids voices", "Braids"),
    (r"braids_mixer|braids_mixer_reverb|braids_stereo_panorama|braids_peak_[lr]", "Braids bus", "Braids"),
    (r"braids_flanger_[lr]", "Braids flanger", "Braids"),
    (r"Drum\[\d+\]|WAV_preview_PSRAM", "Sample players (drums + multisample)", "Samples"),
    (r"sample_envelope\[\d+\]|Drum_filter\[\d+\]", "Sample envelopes + filters", "Samples"),
    (r"drum_mixer_[lr]|drum_reverb_send_mixer_[lr]|drum_mixer_peak_[lr]", "Sample mixers", "Samples"),
    (r"lxr_drums|lxrdrums_peaks\[\d\]", "LXR drums (incl. its FX bus)", "LXR drums"),
    (r"synth_drums\(\)::drums|synth_drums_peak_[lr]", "Synth drums", "Synth drums"),
    (r"granularPoly|granular_filter_[lr]", "Granular", "Granular"),
    (r"synthTrio\[\d+\]|trio_\w+_obj\[\d\]", "Trio", "Trio"),
    (r"synthAnalog\[\d+\]|analog_\w+_obj\[\d\]", "Analog", "Analog"),
    (r"ambient_garden_engine", "Ambient Garden", "Ambient Garden"),
    (r"as_sc_mixer_[lr]", "Trio + Analog sum (as_sc_mixer, no output)", None),
    (r"global_delay_in_mixer\[\d\]", "Delay send mixers", None),
    (r"global_delay_filter\[\d\]|global_delay_filter_mixer\[\d\]|delay_fb_mixer\[\d\]|Gate\[\d\]|delay_fx\[\d\]"
     r"|delay_mixer\[\d\]|delay_mono2stereo\[\d\]", "Master delays (2)", None),
    (r"reverb_mixer_[lr]", "Reverb send mixers", None),
    (r"reverb|reverb_return_peak_[lr]", "Reverb (plate)", None),
    (r"master_mixer_[lr]|sidechain_mixer_[lr]|finalized_mixer_[lr]|volume_[lr]|stereo2mono",
     "Master, sidechain, final mixers", None),
    (r"fade_sidechain_[lr]", "Sidechain fade", None),
    (r"MultiBandCompressor|mb_(?:before|after)_[lr]", "Multiband compressor", None),
    (r"i2s1|usb1|spdif3|scope|record_queue_[lr]|master_peak_[lr]|dc1", "Outputs, scope, meters", None),
]
RULES = [(re.compile("(?:" + p + ")$"), g, t) for p, g, t in RULES]


def classify(name):
    name = name.lstrip("*")
    for pattern, group, task in RULES:
        m = pattern.match(name)
        if m:
            fill = lambda s: s.replace("{1}", str(int(m.group(1)) + 1)) if m.groups() else s
            return fill(group), fill(task) if task else None
    return "other: " + name, None


def parse(path):
    head, objects = {}, []
    with open(path) as f:
        for line in f:
            w = line.split()
            if not w:
                continue
            if w[0] == "audioprof":
                head.update(kv.split("=") for kv in w[2:])
            elif w[0] in ("block", "update_all", "objects", "period", "resampler"):
                head[w[0]] = {k: float(v) for k, v in (kv.split("=") for kv in w[1:])}
            elif w[0] == "period_frames":
                head["period_frames"] = int(w[1])
            elif w[0].isdigit():
                edges = [tuple(int(x) for x in e[1:].split(":")) for e in w[7:]]
                objects.append(dict(idx=int(w[0]), type=w[1], name=w[2], active=int(w[3]),
                                    n=int(w[4]), mean=float(w[5]), max=float(w[6]), edges=edges))
    return head, objects


def makespan(tasks, threads):
    loads = [0.0] * threads
    for t in sorted(tasks, reverse=True):
        loads[loads.index(min(loads))] += t
    return max(loads)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("dumps", nargs="+", help="LABEL=FILE")
    ap.add_argument("--threads", default="2,3,4")
    ap.add_argument("--sync-us", default="10,30", help="cost of one thread handoff on the target (--scale), us")
    ap.add_argument("--desktop-sync-us", default="2,5", help="cost of one thread handoff on the desktop, us")
    # 480 frames per period, at the engine's 48 kHz (a 44.1 kHz build: 480 / 48000 * 44100 / 128)
    ap.add_argument("--blocks-per-period", type=float, default=480 / 128)
    ap.add_argument("--scale", action="append", default=[], help="LABEL=FACTOR: the target CPU's times / these")
    args = ap.parse_args()
    threads = [int(x) for x in args.threads.split(",")]
    target_syncs = [float(x) for x in args.sync_us.split(",")]
    desktop_syncs = [float(x) for x in args.desktop_sync_us.split(",")]
    scale = dict((k, float(v)) for k, v in (s.split("=") for s in args.scale))

    states = []
    for d in args.dumps:
        label, path = d.split("=", 1)
        head, objects = parse(path)
        block_ns = float(head["block_ns"])
        groups, tasks, kinds, types = {}, {}, {}, {}
        for o in objects:
            if not o["n"]:
                continue
            g, t = classify(o["name"])
            groups[g] = groups.get(g, 0.0) + o["mean"] * o["n"] / head["objects"]["n"]
            kinds[g] = "parallel" if t else "serial"
            types.setdefault(g, set()).add(re.sub(r"<.*>", "<>", o["type"]))
            if t:
                tasks[t] = tasks.get(t, 0.0) + o["mean"] * o["n"] / head["objects"]["n"]
        states.append(dict(label=label, head=head, objects=objects, groups=groups, tasks=tasks, kinds=kinds,
                           types=types, block_ns=block_ns))

    # the graph (of the first dump): edges from a shared object into a task;
    # edges against the update order (the destination reads the block one
    # update later); the phases of the shared objects: before the tasks (they
    # feed a task, or read a task's block of the last update: must run before
    # it writes) or after them (they read a task's block of this update)
    s0 = states[0]
    by_idx = {o["idx"]: o for o in s0["objects"]}
    task_of = {o["idx"]: classify(o["name"])[1] for o in s0["objects"]}
    into, back = [], []
    for o in s0["objects"]:
        for out, dst, inp in o["edges"]:
            if dst not in by_idx:
                continue
            dt = task_of[dst]
            if dt and dt != task_of[o["idx"]]:
                into.append("%s -> %s" % (o["name"], by_idx[dst]["name"]))
            if dst <= o["idx"]:
                back.append("%s -> %s" % (o["name"], by_idx[dst]["name"]))
    preds = {i: [] for i in by_idx}
    for o in s0["objects"]:
        for out, dst, inp in o["edges"]:
            if dst in by_idx:
                preds[dst].append(o["idx"])
    serial = [i for i in sorted(by_idx) if not task_of[i] and by_idx[i]["n"]]
    after, before = set(), set()
    for i in serial:		# list order: after the tasks if fed in this update by a task or a later one
        if any(p < i and (task_of[p] or p in after) for p in preds[i]):
            after.add(i)
    for i in reversed(serial):	# before the tasks if a task (or an earlier one) needs it first
        succ = [d for _, d, _ in by_idx[i]["edges"] if d in by_idx]
        if (   any(task_of[d] for d in succ if d > i)
            or any(task_of[p] for p in preds[i] if p > i)
            or any(d in before for d in succ if d > i)):
            before.add(i)
    conflict = before & after
    w = {o["idx"]: o["mean"] * o["n"] / s0["head"]["objects"]["n"] / 1e3 for o in s0["objects"]}
    # the critical path at object granularity (all edges in update order)
    finish = {}
    for i in sorted(by_idx):
        finish[i] = w[i] + max([finish[p] for p in preds[i] if p < i] + [0.0])
    crit = max(finish.values()) if finish else 0.0

    order = sorted(set(g for s in states for g in s["groups"]),
                   key=lambda g: (states[0]["kinds"].get(g, "z") != "parallel", -max(s["groups"].get(g, 0) for s in states)))
    print("| group | kind | " + " | ".join("%s us/block | %s %%" % (s["label"], s["label"]) for s in states) + " |")
    print("|---|---|" + "---:|---:|" * len(states))
    for g in order:
        kind = next(s["kinds"][g] for s in states if g in s["kinds"])
        cells = " | ".join("%.1f | %.2f" % (s["groups"].get(g, 0) / 1e3, 100 * s["groups"].get(g, 0) / s["block_ns"])
                           for s in states)
        print("| %s | %s | %s |" % (g, kind, cells))
    for key, title in (("objects", "sum of the objects"), ("update_all", "update_all (profiled)"),
                       ("block", "block (update_all + hand-over)")):
        print("| **%s** | | %s |" % (title, " | ".join("%.1f | %.2f" % (s["head"][key]["mean_ns"] / 1e3,
                                                                          100 * s["head"][key]["mean_ns"] / s["block_ns"])
                                                         for s in states)))
    for s in states:
        h = s["head"]
        if h["period"]["n"]:
            frames = h["period_frames"] / h["period"]["n"]
            period_ns = frames / float(h["rate"]) * 1e9
            print("\n%s: period %.0f frames at %s Hz: %.1f us (%.2f %% of %.0f us), resampler %.1f us (%.3f %%), "
                  "period max %.1f us" % (s["label"], frames, h["rate"], h["period"]["mean_ns"] / 1e3,
                                          100 * h["period"]["mean_ns"] / period_ns, period_ns / 1e3,
                                          h["resampler"]["mean_ns"] / 1e3, 100 * h["resampler"]["mean_ns"] / period_ns,
                                          h["period"]["max_ns"] / 1e3))

    print("\nparallel tasks (us/block):")
    for s in states:
        print("  %s: %s" % (s["label"], ", ".join("%s %.1f" % (t, v / 1e3) for t, v in
                                                 sorted(s["tasks"].items(), key=lambda kv: -kv[1]))))

    print("\nestimate per block (us); speedup = total / (serial + makespan(tasks, N) + 2 handoffs);"
          " ideal (no handoff cost) / handoff desktop %s us, target %s us; %.2f blocks per period" % (
              "/".join("%g" % x for x in desktop_syncs), "/".join("%g" % x for x in target_syncs),
              args.blocks_per_period))
    for s in states:
        for f in [1.0] + ([scale[s["label"]]] if s["label"] in scale else []):
            tasks = [v * f / 1e3 for v in s["tasks"].values()]
            par = sum(tasks)
            total = s["head"]["objects"]["mean_ns"] * f / 1e3
            serial = total - par
            where = "desktop" if f == 1.0 else "target (x%.2f)" % f
            syncs = desktop_syncs if f == 1.0 else target_syncs
            line = "  %s, %s: total %.1f, parallel %.1f (%.1f %%), serial %.1f, largest task %.1f;" % (
                s["label"], where, total, par, 100 * par / total, serial, max(tasks))
            for n in threads:
                m = makespan(tasks, n)
                line += " N=%d: ideal %.2fx" % (n, total / (serial + m))
                line += "".join(" / %.2fx" % (total / (serial + m + 2 * sy))
                                for sy in syncs)
                line += ";"
            print(line)
            if f != 1.0:
                bp = args.blocks_per_period
                period_now = total * bp
                for n in threads:
                    m = makespan(tasks, n)
                    print("    N=%d: period %.0f us -> %s" % (n, period_now, ", ".join(
                        "%.0f us (sync %g)" % ((serial + m + 2 * sy) * bp, sy) for sy in [0.0] + syncs)))

    print("\n%s: shared objects before the tasks: %.1f us/block (%s), after: %.1f us/block, both (a third"
          " phase): %s; critical path at object granularity %.1f us/block (of %.1f)" % (
              s0["label"], sum(w[i] for i in before - conflict),
              ", ".join(sorted(set(re.sub(r"\[\d+\]$", "[]", by_idx[i]["name"]) for i in before - conflict))),
              sum(w[i] for i in after - conflict),
              ", ".join(by_idx[i]["name"] for i in sorted(conflict)) or "none", crit, sum(w.values())))
    if into:
        print("\nedges from a shared object (or another task) into a task: " + ", ".join(sorted(set(into))))
    print("\nedges against the update order (one block late): %d, e.g. %s" % (len(back), ", ".join(back[:8])))


if __name__ == "__main__":
    main()
