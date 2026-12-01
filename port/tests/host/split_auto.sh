#!/bin/sh
# The automatic voice split (port/PER_VOICE_PLAN.md, "Consequence"): with
# 3 threads and the default thresholds (split auto, item auto) a J6 holding
# a 6-note chord must be split on this desktop (hand-off ~0.5-2 us per item)
# into 2-6 items, steadily (few flips); with a simulated slow hand-off
# (audiothreads handoff_delay 15: a helper spins 15 us before each item it
# claims, a Cortex-A7's hand-off) it must stop splitting or pack the voices
# into at most 3 items, and the block time must be no worse than with the
# split off (within the noise: 10 %). The null output renders 480-frame
# periods in real time (no --null-manual: the decision depends on timing).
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
	--null-period 480:48000 --audio-threads 3 --audio-overlap 1 > "$OUT/mdt.log" 2>&1 &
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
sys.exit(0 if ok else 1)
EOF
"$PORT/tools/mdtctl.py" --host 127.0.0.1 --port $CONTROL quit >/dev/null 2>&1 || true
wait
exit $failed
