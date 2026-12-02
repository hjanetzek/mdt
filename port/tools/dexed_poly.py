#!/usr/bin/env python3
# dexed_poly.py: Dexed's polyphony against the period (port/PER_VOICE_PLAN.md
# step 5). Holds more and more notes of a sustained FM patch (the init voice
# made an FM sound, as tests/host/dexed_split.sh) on Dexed 1 (16 voices on
# the ports), then on Dexed 2-4 too (24, 32, 48, 64 notes), and per count
# measures with audioprof, for each configuration: 1 thread, 3 threads
# never split (audiothreads split 1000000), 3 threads auto (split auto).
# Control port only (no MIDI device): runs against the desktop's headless
# MDT and on a phone beside pw-top (read B/Q there per window; the script
# prints each window's start time).
#   tools/dexed_poly.py [--port 5000] [--window 8] [--settle 3]
#       [--period 480 48000]   desktop null output: audioprof's period mode
#       [--counts 1,4,8,12,16,24,32,48,64] [--configs 1,3never,3auto]
#       [--dump /tmp/dexed_poly]  where audioprof dumps (on the MDT's machine)
#       [--engine msfa|mki|opl]   Dexed's FM engine (System menu) for the run
# Output per window: block_us (mean / max) and, with a period, period_us
# (mean / max) and load = period mean / period length; at the end a table
# (no dump file readable, e.g. MDT on another machine: the times are left
# out; read B/Q in pw-top per window).
# The instance's notes go through the test aid "dexed note I N V".
import argparse, os, re, socket, sys, time

ap = argparse.ArgumentParser()
ap.add_argument('--port', type=int, default=5000)
ap.add_argument('--host', default='127.0.0.1')
ap.add_argument('--window', type=float, default=8.0)
ap.add_argument('--settle', type=float, default=3.0)
ap.add_argument('--period', type=int, nargs=2, metavar=('FRAMES', 'RATE'))
ap.add_argument('--counts', default='1,4,8,12,16,24,32,48,64')
ap.add_argument('--configs', default='1,3never,3auto')
ap.add_argument('--dump', default='/tmp/dexed_poly')
ap.add_argument('--engine', default='', help='msfa|mki|opl (Dexed\'s FM engine, all instances; default: as configured)')
args = ap.parse_args()

s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); s.settimeout(10)
def ctl(c):
    s.sendto(c.encode(), (args.host, args.port))
    while True:
        d, _ = s.recvfrom(65535); t = d.decode(errors='replace')
        if not t.startswith('vmidi '): return t

POLY = 16
INSTANCES = 4
counts = [int(c) for c in args.counts.split(',')]
configs = args.configs.split(',')
os.makedirs(args.dump, exist_ok=True)

def patch(i):			# the init voice as a sustained FM sound
    ctl('dexed init %d' % i)
    def op(n, param, v): ctl('dexed data %d %d %d' % (i, (6 - n) * 21 + param, v))
    for n, level in ((1, 99), (2, 72), (3, 90), (4, 66), (5, 60), (6, 55)):
        op(n, 16, level)
        op(n, 3, 60)
    op(2, 18, 3); op(3, 18, 2); op(5, 18, 5); op(1, 14, 2)
    for a, v in ((135, 6), (137, 30), (139, 15), (140, 20), (143, 3)):
        ctl('dexed data %d %d %d' % (i, a, v))

def notes_of(count):		# (instance, note) for count notes, 16 per instance
    return [(n // POLY, 36 + 3 * (n % POLY)) for n in range(count)]

def configure(c):
    if c == '1':
        ctl('audiothreads 1')
    else:
        ctl('audiothreads %s' % c[0])
        ctl('audiothreads split %s' % ('1000000' if c.endswith('never') else 'auto'))

def field(t, k):
    m = re.search(r'(?:^| )' + re.escape(k) + r'=(\S+)', t); return m.group(1) if m else None

def window(label):
    time.sleep(args.settle)
    ctl('audioprof start' + (' %d %d' % tuple(args.period) if args.period else ''))
    start = time.strftime('%H:%M:%S')
    time.sleep(args.window)
    ctl('audioprof stop')
    path = '%s/%s.txt' % (args.dump, label)
    ctl('audioprof dump %s' % path)
    at = ctl('audiothreads')
    r = {'start': start, 'split': '%s/%s' % (field(at, 'split_tasks'), field(at, 'split_items'))}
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

for i in range(INSTANCES):
    if args.engine:
        ctl('dexed engine %d %s' % (i, args.engine))
    patch(i)
    ctl('dexed split %d on' % i)
results = {}
for c in configs:
    configure(c)
    held = []
    for count in counts:
        want = notes_of(count)
        for i, n in want:
            if (i, n) not in held:
                ctl('dexed note %d %d 100' % (i, n)); held.append((i, n))
        r = window('%s-%d' % (c, count))
        results[(c, count)] = r
        line = '%s %-7s notes %2d: block %s us' % (r['start'], c, count,
               '%.1f / %.1f' % r['block'] if 'block' in r else '-')
        if 'period' in r:
            line += ', period %.0f / %.0f us, load %.2f / %.2f' % (r['period'] + r['load'])
        line += ', split tasks/items %s' % r['split']
        print(line, flush=True)
    for i, n in held:
        ctl('dexed note %d %d 0' % (i, n))
    time.sleep(2)
ctl('audiothreads split auto')

print('\nengine %s' % (field(ctl('dexed 0'), 'engine') or '?'))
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
