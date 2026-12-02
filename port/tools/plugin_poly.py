#!/usr/bin/env python3
# plugin_poly.py: a synth plugin's polyphony against the period
# (port/PER_VOICE_PLAN.md step 4; dexed_poly.py for Dexed). Selects the
# plugin into a slot, sets its voices (the parameter "Voices" if it has one)
# and holds more and more notes there through the test aid ("plugin note S N
# V"), and per count measures with audioprof, for each configuration: 1
# thread, 3 threads never split (audiothreads split 1000000), 3 threads auto
# (split auto). Control port only (no MIDI device): runs against the
# desktop's headless MDT and on a phone beside pw-top (read B/Q there per
# window; the script prints each window's start time).
#   tools/plugin_poly.py --plugin OB [--port 5000] [--slot 0] [--window 8] [--settle 3]
#       [--period 480 48000]   desktop null output: audioprof's period mode
#       [--counts 1,2,4,8,12,16,24,32] [--configs 1,3never,3auto]
#       [--voices N]           the plugin's "Voices" (default: the largest count)
#       [--set P=V ...]        plugin parameters by index ("plugin set S P V"), after the voices
#       [--split on|off]       the slot's voice parts (off: render(), "plugin split S off")
#       [--dump /tmp/plugin_poly]  where audioprof dumps (on the MDT's machine)
# Output per window: block_us (mean / max) and, with a period, period_us
# (mean / max) and load = period mean / period length; at the end a table
# and, per configuration, the block's growth per note between the smallest
# and the largest count (us per voice; no dump file readable, e.g. MDT on
# another machine: the times are left out, read B/Q in pw-top per window).
# The slot's notes stay held until the next configuration; the plugin stays
# selected at the end (threads: the last configuration's, split auto).
import argparse, os, re, socket, sys, time

ap = argparse.ArgumentParser()
ap.add_argument('--plugin', required=True)
ap.add_argument('--port', type=int, default=5000)
ap.add_argument('--host', default='127.0.0.1')
ap.add_argument('--slot', type=int, default=0)
ap.add_argument('--window', type=float, default=8.0)
ap.add_argument('--settle', type=float, default=3.0)
ap.add_argument('--period', type=int, nargs=2, metavar=('FRAMES', 'RATE'))
ap.add_argument('--counts', default='1,2,4,8,12,16,24,32')
ap.add_argument('--configs', default='1,3never,3auto')
ap.add_argument('--voices', type=int, default=0)
ap.add_argument('--set', action='append', default=[], metavar='P=V')
ap.add_argument('--split', default='on', choices=('on', 'off'))
ap.add_argument('--dump', default='/tmp/plugin_poly')
args = ap.parse_args()

s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); s.settimeout(10)
def ctl(c):
    s.sendto(c.encode(), (args.host, args.port))
    while True:
        d, _ = s.recvfrom(65535); t = d.decode(errors='replace')
        if not t.startswith('vmidi '): return t

def field(t, k):
    m = re.search(r'(?:^| )' + re.escape(k) + r'=(\S+)', t); return m.group(1) if m else None

counts = [int(c) for c in args.counts.split(',')]
configs = args.configs.split(',')
os.makedirs(args.dump, exist_ok=True)
S = args.slot

reply = ctl('plugin select %d %s' % (S, args.plugin))
if not reply.startswith('slot='):
    sys.exit('plugin select: %s' % reply)
print(reply)
voices = args.voices or max(counts)
r = ctl('plugin param %d Voices %d' % (S, voices))
if not r.startswith('error'):
    print(r)
for pv in args.set:
    p, v = pv.split('=')
    print(ctl('plugin set %d %s %s' % (S, p, v)))
print(ctl('plugin split %d %s' % (S, args.split)))

def notes_of(count):		# spread over five octaves from C2
    return [36 + (n * 7) % 60 + (n * 7) // 60 for n in range(count)]

def configure(c):
    if c == '1':
        ctl('audiothreads 1')
    else:
        ctl('audiothreads %s' % c[0])
        ctl('audiothreads split %s' % ('1000000' if c.endswith('never') else 'auto'))

def window(label):
    time.sleep(args.settle)
    ctl('audioprof start' + (' %d %d' % tuple(args.period) if args.period else ''))
    start = time.strftime('%H:%M:%S')
    time.sleep(args.window)
    ctl('audioprof stop')
    path = '%s/%s.txt' % (args.dump, label)
    ctl('audioprof dump %s' % path)
    at = ctl('audiothreads')
    st = ctl('plugin %d' % S)
    r = {'start': start, 'split': '%s/%s' % (field(at, 'split_tasks'), field(at, 'split_items')),
         'parts': field(st, 'parts')}
    try:
        txt = open(path).read()	# MDT on this machine
    except OSError:
        return r
    m = re.search(r'^block n=\d+ mean_ns=(\d+) max_ns=(\d+)', txt, re.M)
    if m: r['block'] = (int(m.group(1)) / 1000, int(m.group(2)) / 1000)
    m = re.search(r'^period n=(\d+) mean_ns=(\d+) max_ns=(\d+)', txt, re.M)
    if m and int(m.group(1)) > 0 and args.period:
        length = args.period[0] * 1e6 / args.period[1]
        r['period'] = (int(m.group(2)) / 1000, int(m.group(3)) / 1000)
        r['load'] = (r['period'][0] / length, r['period'][1] / length)
    return r

results = {}
for c in configs:
    configure(c)
    held = []
    for count in counts:
        for n in notes_of(count):
            if n not in held:
                ctl('plugin note %d %d 100' % (S, n)); held.append(n)
        r = window('%s-%s-%d' % (args.plugin, c, count))
        results[(c, count)] = r
        line = '%s %-7s notes %2d: block %s us' % (r['start'], c, count,
               '%.1f / %.1f' % r['block'] if 'block' in r else '-')
        if 'period' in r:
            line += ', period %.0f / %.0f us, load %.2f / %.2f' % (r['period'] + r['load'])
        line += ', parts %s, split tasks/items %s' % (r['parts'], r['split'])
        print(line, flush=True)
    for n in held:
        ctl('plugin note %d %d 0' % (S, n))
    time.sleep(2)
ctl('audiothreads split auto')

print('\nplugin %s, voices %d, split %s' % (args.plugin, voices, args.split))
print('notes | ' + ' | '.join(configs) + '   (block us mean%s)' % (', period load mean' if args.period else ''))
for count in counts:
    cells = []
    for c in configs:
        r = results.get((c, count), {})
        cell = '%.1f' % r['block'][0] if 'block' in r else '-'
        if 'load' in r:
            cell += ' / %.2f' % r['load'][0]
        cells.append(cell)
    print('%5d | %s' % (count, ' | '.join(cells)))
lo, hi = min(counts), max(counts)
for c in configs:
    a, b = results.get((c, lo), {}), results.get((c, hi), {})
    if 'block' in a and 'block' in b and hi > lo:
        print('%-7s %.2f us per voice per block (%d -> %d notes)' % (c, (b['block'][0] - a['block'][0]) / (hi - lo), lo, hi))
