#!/bin/sh
# Threads identity: the audio output rendered with 1 thread and with N threads
# (default 3; the overlap on, 480-frame periods at 48 kHz) must be identical
# in every sample, also in decaying tails down into the denormal range. A
# J6 chord and 4-note chords on the MIDI channels the pristine performance
# answers deterministically (all but 10, drums, and 11, granular: random grains)
# are struck while the null output stands still (--null-manual), released
# after 2 s, then 60 s of release and reverb tails are rendered and recorded.
# Each case runs once per thread count; the flush-to-zero bits are switched
# on the render thread after the helpers started (audiothreads ftz 1): the
# helpers must take them (AudioStream.cpp; checked: fp_set > 0 in the
# audiothreads reply). Note: the graph's output is 16 bit, so values in the
# denormal range never reach it: today FTZ on and off give identical
# recordings (checked 2026-12-01); the case guards against a branch on a
# float state (silence detection) and future float outputs.
#   tests/host/threads_identity.sh [THREADS ...]     default: 3
#   MDT=host/build-tsan/mdt MDT_TEST_PORT=5151 tests/host/threads_identity.sh 2 3
set -e
HERE="$(dirname "$(readlink -f "$0")")"
PORT="$HERE/../.."
CONTROL=${MDT_TEST_PORT:-5100}
IMAGES="$HERE/build"
OUT="$IMAGES/identity"
mkdir -p "$OUT"
if [ ! -f "$IMAGES/pristine.img" ] || [ -n "$(find "$PORT/../MicroDexed-touch/addon/SD" -newer "$IMAGES/pristine.img" | head -1)" ]; then
	"$PORT/tools/mksdimage.sh" "$IMAGES/pristine.img" >/dev/null
fi
[ $# -gt 0 ] || set -- 3

# run LABEL THREADS FTZ GATE: one recording
run()
{
	cp --sparse=always "$IMAGES/pristine.img" "$OUT/sd.img"
	"${MDT:-$PORT/host/build/mdt}" --headless --no-alsa --no-mlock --port $CONTROL --sd "$OUT/sd.img" \
		--null-period 480:48000 --null-manual --audio-threads $2 --audio-overlap 1 --audio-gate $4 \
		--record "$OUT/$1.wav" > "$OUT/$1.log" 2>&1 &
	sleep 6
	python3 - $CONTROL $3 >> "$OUT/$1.log" <<'EOF'
import socket, sys, time
port = int(sys.argv[1]); ftz = int(sys.argv[2])
s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); s.settimeout(5)
addr = ('127.0.0.1', port)
def ctl(c):
    s.sendto(c.encode(), addr)
    while True:
        d, _ = s.recvfrom(65535); t = d.decode(errors='replace')
        if not t.startswith('vmidi '): return t
def send(msgs):
    for i in range(0, len(msgs), 16):
        ctl('vmidi send ' + ''.join('%02X%02X%02X%02X' % (st >> 4, st, a, b) for st, a, b in msgs[i:i + 16]))
def step(n):			# n periods, then wait until rendered
    ctl('audiostep %d' % n)
    while not ctl('audiostep').startswith('steps=0 '):
        time.sleep(0.02)
step(50)			# the helpers run (3 threads) before the bits change
print(ctl('audiothreads ftz %d' % ftz))
print(ctl('plugin select 0 J6'))
time.sleep(0.5)
step(10)
print(ctl('vmidi attach Test Keys'))
time.sleep(0.5)
J6 = (48, 55, 60, 64, 67)
for n in J6:
    ctl('plugin note 0 %d 110' % n)
notes = [(c, n) for c in range(16) if c not in (9, 10) for n in (60, 64, 67, 71)]
send([(0x90 | c, n, 110) for c, n in notes])
time.sleep(1.0)			# the sketch takes the notes
step(200)			# 2 s
for n in J6:
    ctl('plugin note 0 %d 0' % n)
send([(0x80 | c, n, 0) for c, n in notes])
time.sleep(1.0)
step(6000)			# 60 s of tails
print(ctl('audiothreads'))
print(ctl('mdtstats'))
EOF
	"$PORT/tools/mdtctl.py" --host 127.0.0.1 --port $CONTROL quit >/dev/null 2>&1 || true
	wait
}

# compare A B: identical samples (after the WAV header)
compare()
{
	python3 - "$OUT/$1.wav" "$OUT/$2.wav" <<'EOF'
import sys, array, math
def load(p):
    a = array.array('h'); a.frombytes(open(p, 'rb').read()[44:]); return a
a = load(sys.argv[1]); b = load(sys.argv[2])
n = min(len(a), len(b))
first = next((i for i in range(n) if a[i] != b[i]), None)
tail = a[n // 2:n]		# the last 30 s: how loud the tails still are
print('blocks %d / %d, tail rms %.2f peak %d,' % (len(a) // 256, len(b) // 256,
      math.sqrt(sum(v * v for v in tail) / max(1, len(tail))), max((abs(v) for v in tail), default=0)), end=' ')
if first is None and len(a) == len(b) and n > 0:
    print('identical'); sys.exit(0)
print('first difference at block', None if first is None else first // 256,
      'differing samples', sum(1 for i in range(n) if a[i] != b[i])); sys.exit(1)
EOF
}

# ftz 1 with the worth gate off (every block on N threads), ftz 0 with the
# gate at its default (blocks switch between serial and N threads)
failed=0
for ftz in 1 0; do
	gate=$([ $ftz = 1 ] && echo 0 || echo 30)
	run "t1-ftz$ftz" 1 $ftz $gate
	for n in "$@"; do
		run "t$n-ftz$ftz" $n $ftz $gate
		# the helpers took the render thread's bits (fp_set > 0) after the switch
		sets=$(sed -n 's/.* fp_set=\([0-9]*\).*/\1/p' "$OUT/t$n-ftz$ftz.log" | tail -1)
		if [ $ftz = 1 ] && [ "${sets:-0}" = 0 ]; then
			echo "FAIL threads_identity: $n threads, ftz 1: no helper took the render thread's bits (fp_set=0)"
			failed=1
		elif compare "t1-ftz$ftz" "t$n-ftz$ftz"; then
			echo "PASS threads_identity: 1 = $n threads, ftz $ftz, gate $gate us (helpers' fp bits set $sets times)"
		else
			echo "FAIL threads_identity: 1 != $n threads, ftz $ftz (logs: $OUT)"
			failed=1
		fi
	done
done
exit $failed
