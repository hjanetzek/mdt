#!/bin/sh
# The automatic voice split (port/PER_VOICE_PLAN.md, steps 3b and 3c): with
# 3 threads and the default thresholds (split auto, item auto, must auto),
# in real time (480-frame periods of the null output, no --null-manual: the
# decision depends on timing):
# - J6, a 6-note chord: split on this desktop (hand-off ~0.5-2 us per item)
#   into 2-6 items, steadily (few flips); with a simulated slow hand-off
#   (audiothreads handoff_delay 15: a helper spins 15 us before each voice
#   item it claims, a Cortex-A7's hand-off) not split or into at most 3
#   items, the block no worse than with the split off (10 %);
# - (a) OB, 32 voices slowed to more than a core ("plugin slow 0 100": each
#   voice busy-waits 100 us per block, the instance ~3.6 ms per 2.67 ms
#   block, as OB at 32 voices on the A7): auto must split (must=1), its
#   block within 15 % of the forced split's (audiothreads split 0) and below
#   half of the unsplit one's;
# - (b) Dexed, 16 voices, simulated hand-off 15 us (its split wall above its
#   whole one, as on the A7): auto stays whole, its block within 10 % of
#   never splitting, at most 2 trials in 10 s;
# - (c) one OB instance growing from 4 voices (hand-off 40 us: whole) to 32
#   and then slowed: split within 1 s of each step;
# - (d) back to 4 voices, not slowed: whole again within 3 s.
#   tests/host/split_auto.sh
#   MDT_TEST_PORT=5159 tests/host/split_auto.sh
set -e
HERE="$(dirname "$(readlink -f "$0")")"
PORT="$HERE/../.."
CONTROL=${MDT_TEST_PORT:-5100}
IMAGES="$HERE/build"
OUT="$IMAGES/split_auto"
mkdir -p "$OUT"
if [ ! -f "$IMAGES/pristine.img" ] || [ -n "$(find "$PORT/../MicroDexed-touch/addon/SD" -newer "$IMAGES/pristine.img" | head -1)" ]; then
	"$PORT/tools/mksdimage.sh" "$IMAGES/pristine.img" >/dev/null
fi
cp --sparse=always "$IMAGES/pristine.img" "$OUT/sd.img"
"${MDT:-$PORT/host/build/mdt}" --headless --no-alsa --no-mlock --port $CONTROL --sd "$OUT/sd.img" \
	--null-period 480:48000 --idle-dsp off --audio-threads 3 --audio-overlap 1 > "$OUT/mdt.log" 2>&1 &
sleep 6
failed=0
python3 - $CONTROL "$OUT" <<'EOF' || failed=1
import socket, sys, time, re
port = int(sys.argv[1]); out = sys.argv[2]
s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); s.settimeout(10)
def ctl(c):
    s.sendto(c.encode(), ('127.0.0.1', port))
    while True:
        d, _ = s.recvfrom(65535); t = d.decode(errors='replace')
        if not t.startswith('vmidi '): return t
def field(t, k):
    m = re.search(r'(?:^| )' + re.escape(k) + r'=(\S+)', t); return m.group(1) if m else None
def block_us(cmd, window=3.0):
    ctl(cmd)
    time.sleep(3.0)			# the decision settles
    ctl('audioprof start 480 48000')
    time.sleep(window)
    ctl('audioprof stop')
    ctl('audioprof dump %s/prof.txt' % out)
    m = re.search(r'^block n=\d+ mean_ns=(\d+)', open(out + '/prof.txt').read(), re.M)
    return int(m.group(1)) / 1000
ok = True
def check(cond, text):
    global ok
    print(('PASS' if cond else 'FAIL') + ' split_auto: ' + text)
    ok = ok and cond
ctl('plugin select 0 J6')
ctl('plugin param 0 Chorus 2')
for n in (48, 55, 60, 64, 67, 70):
    ctl('plugin note 0 %d 110' % n)
a = ctl('audiothreads')
check(field(a, 'split_us') == 'auto' and field(a, 'item_us') == 'auto', 'the defaults are auto (%s %s)' % (field(a, 'split_us'), field(a, 'item_us')))
# steady: 5 samples (1 s apart) in a row that satisfy good(), within 25 s
# (a transient on a loaded machine can make the estimate pessimistic for a
# few seconds; the probes measure again)
def steady(good, label):
    time.sleep(3)
    run = []; seen = []
    for i in range(25):
        time.sleep(1)
        a = ctl('audiothreads')
        sample = (int(field(a, 'split_tasks')), int(field(a, 'split_items')))
        seen.append(sample)
        run = run + [sample] if good(*sample) else []
        if len(run) == 5:
            break
    a = ctl('audiothreads parts')
    print('  ' + ' '.join('%s=%s' % (k, field(a, k)) for k in ('handoff_ns', 'handoff_cold_hot_ns', 'item_min_ns', 'decided', 'flips', 'probes', 'split_task_ns', 'split_ideal_ns', 'whole_task_ns', 'saving_ns', 'whole_ref_ns')))
    check(len(run) == 5, '%s (tasks, items per second: %s)' % (label, seen))
    return seen
# fast hand-off: split into 2..6 items, steadily
seen = steady(lambda t, n: t >= 1 and 2 <= n <= 6, 'J6 split on this desktop, 2-6 items')
ctl('audiothreads diag 0')		# the flips from here
time.sleep(5)
a = ctl('audiothreads')
check(int(field(a, 'flips')) <= 2, 'steady (flips=%s in 5 s)' % field(a, 'flips'))
# a slow hand-off: no split, or at most 3 items
ctl('audiothreads handoff_delay 15')
steady(lambda t, n: t == 0 or n <= 3, 'hand-off 15 us: not split or at most 3 items')
# its block time against the split off (the better of two rounds each)
auto = min(block_us('audiothreads split auto'), block_us('audiothreads split auto'))
off = min(block_us('audiothreads split 1000000'), block_us('audiothreads split 1000000'))
check(auto <= off * 1.10, 'hand-off 15 us: block %.1f us auto, %.1f us split off' % (auto, off))
ctl('audiothreads split auto handoff_delay 0')
for n in (48, 55, 60, 64, 67, 70):
    ctl('plugin note 0 %d 0' % n)

# the statistics and the entry of the task with parts with the most (the
# instance under test; an idle one's entry stays)
def parts():
    a = ctl('audiothreads parts')
    head, _, rest = a.partition(' part_task=')
    entries = ['part_task=' + e for e in rest.split(' part_task=')] if rest else []
    entry = max(entries, key=lambda e: int(field(e, 'k') or 0), default='')
    f = {k: field(head, k) for k in ('split_tasks', 'split_items', 'probes', 'musts', 'refs', 'handoff_ns')}
    f.update({k: field(entry, k) for k in ('k', 'must', 'reason', 'meas', 'saving_ns', 'split_wall_ns', 'whole_ref_ns')})
    return a, f
held = []
def voices(count):		# OB notes on slot 0: count held
    global held
    want = [36 + (n * 7) % 60 + (n * 7) // 60 for n in range(count)]
    for n in held:
        if n not in want: ctl('plugin note 0 %d 0' % n)
    for n in want:
        if n not in held: ctl('plugin note 0 %d 100' % n)
    held = want
# until(good, limit): seconds until good(split_tasks, split_items) holds, polled every 0.1 s
def until(good, limit):
    t0 = time.time()
    while time.time() - t0 < limit:
        a = ctl('audiothreads')
        if good(int(field(a, 'split_tasks')), int(field(a, 'split_items'))):
            return time.time() - t0
        time.sleep(0.1)
    return None

# (a) OB at 32 voices, slowed to more than a core: must split
print(ctl('plugin select 0 OB'))
ctl('plugin param 0 Voices 32')
print(ctl('plugin slow 0 100'))
voices(32)
steady(lambda t, n: t >= 1 and n >= 2, '(a) OB 32 voices slowed: split')
a, f = parts()
print('  ' + ' '.join('%s=%s' % kv for kv in f.items()))
check(f['must'] == '1', '(a) the task must split (must=%s reason=%s)' % (f['must'], f['reason']))
auto = min(block_us('audiothreads split auto'), block_us('audiothreads split auto'))
forced = min(block_us('audiothreads split 0'), block_us('audiothreads split 0'))
never = block_us('audiothreads split 1000000')
check(auto <= forced * 1.15 and auto * 2 < never, '(a) block %.0f us auto, %.0f forced split, %.0f never' % (auto, forced, never))
ctl('audiothreads split auto')
voices(0)
ctl('plugin slow 0 0')
ctl('plugin select 0 none')

# (b) Dexed 16 voices with a simulated hand-off of 15 us: stays whole
def op(n, param, v): ctl('dexed data 0 %d %d' % ((6 - n) * 21 + param, v))
ctl('dexed init 0')
for n, level in ((1, 99), (2, 72), (3, 90), (4, 66), (5, 60), (6, 55)):
    op(n, 16, level); op(n, 3, 60)
op(2, 18, 3); op(3, 18, 2); op(5, 18, 5); op(1, 14, 2)
for addr, v in ((135, 6), (137, 30), (139, 15), (140, 20), (143, 3)):
    ctl('dexed data 0 %d %d' % (addr, v))
ctl('dexed split 0 on')
for i in range(16):
    ctl('dexed note 0 %d 100' % (40 + 2 * i))
ctl('audiothreads handoff_delay 15 diag 0')	# the estimate and the counters from here
steady(lambda t, n: t == 0, '(b) Dexed 16 voices, hand-off 15 us: whole')
a, f = parts()
print('  since the reset: probes=%s flips=%s reason=%s meas=%s' % (f['probes'], field(a, 'flips'), f['reason'], f['meas']))
ctl('audiothreads diag 0')		# the counters from here
time.sleep(10)
a, f = parts()
print('  ' + ' '.join('%s=%s' % kv for kv in f.items()))
check(int(f['probes']) <= 2, '(b) at most 2 trials in 10 s (probes=%s)' % f['probes'])
auto = min(block_us('audiothreads split auto'), block_us('audiothreads split auto'))
never = min(block_us('audiothreads split 1000000'), block_us('audiothreads split 1000000'))
check(auto <= never * 1.10, '(b) block %.1f us auto, %.1f us never' % (auto, never))
ctl('audiothreads split auto')
for i in range(16):
    ctl('dexed note 0 %d 0' % (40 + 2 * i))

# (c) one OB instance growing, a slow hand-off (40 us)
ctl('audiothreads handoff_delay 40')
ctl('plugin select 0 OB')
ctl('plugin param 0 Voices 32')
held = []
voices(4)
steady(lambda t, n: t == 0, '(c) OB 4 voices, hand-off 40 us: whole')
voices(32)
took = until(lambda t, n: t >= 1, 5)
a, f = parts()
print('  ' + ' '.join('%s=%s' % kv for kv in f.items()))
check(took is not None and took <= 1.0, '(c) 4 -> 32 voices: split after %s s' % (None if took is None else '%.2f' % took))
time.sleep(2)
ctl('plugin slow 0 100')
t0 = time.time(); took = None
while time.time() - t0 < 5:
    a, f = parts()
    if f['must'] == '1' and int(f['split_tasks']) >= 1:
        took = time.time() - t0
        break
    time.sleep(0.1)
print('  ' + ' '.join('%s=%s' % kv for kv in f.items()))
check(took is not None and took <= 1.0 and f['must'] == '1', '(c) slowed: must split after %s s (must=%s)' % (None if took is None else '%.2f' % took, f['must']))
# (d) back to 4 voices, not slowed: whole again
ctl('plugin slow 0 0')
voices(4)
took = until(lambda t, n: t == 0, 6)
a, f = parts()
print('  ' + ' '.join('%s=%s' % kv for kv in f.items()))
check(took is not None and took <= 3.0, '(d) 32 -> 4 voices: whole after %s s' % (None if took is None else '%.2f' % took))
ctl('audiothreads handoff_delay 0')
sys.exit(0 if ok else 1)
EOF
"$PORT/tools/mdtctl.py" --host 127.0.0.1 --port $CONTROL quit >/dev/null 2>&1 || true
wait
exit $failed
