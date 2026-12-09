#!/bin/sh
# Dexed's voice parts (port/PER_VOICE_PLAN.md step 5): one Dexed instance at
# its full polyphony (16 voices on the ports) rendered with getSamples() as
# before ("dexed split 0 off", one thread: the reference) must give the same
# recording, sample for sample, as its voice parts serially ("on", one
# thread: begin, voice 0..15, mix), split by the scheduler over 2 and 3
# threads (split, item and gate thresholds 0: one voice per item, the join on
# the thread finishing the last) and with the parts reversed ("reverse"),
# with the overlap on and off. The patch: the init voice made an FM sound
# (algorithm 1 with every operator sounding, feedback, the LFO on pitch and
# amplitude, release rates 60), so it sustains while held and has a release
# tail. 16 notes are struck while the null output stands still
# (--null-manual), after 1 s four of them are released and five struck (the
# fifth steals a voice), after 2 s all are released, then 4 s of release.
# The scratch's guard floats must stay untouched (guard=0 in "dexed 0"); with
# 2+ threads the scheduler must have split the instance and helpers must
# have run joins (audiothreads: split_blocks, joins_helper).
#   tests/host/dexed_split.sh [CASE ...]   CASE: MODE:THREADS:OVERLAP, default
#        on:1:1 on:2:1 on:3:1 reverse:3:1 on:2:0 on:3:0 reverse:3:0 (against off:1:1)
#   MDT_TEST_PORT=5163 tests/host/dexed_split.sh
#   MDT_AUDIO_SPLIT / MDT_AUDIO_ITEM / MDT_AUDIO_GATE: the thresholds (default 0)
# A difference prints the first differing block and the largest difference
# in 16-bit samples.
set -e
HERE="$(dirname "$(readlink -f "$0")")"
PORT="$HERE/../.."
CONTROL=${MDT_TEST_PORT:-5100}
SPLIT=${MDT_AUDIO_SPLIT:-0}
ITEM=${MDT_AUDIO_ITEM:-0}
GATE=${MDT_AUDIO_GATE:-0}
. "$HERE/pristine.sh"	# MDT, PRISTINE, IMAGES
OUT="$IMAGES/dexed_split"
mkdir -p "$OUT"
[ $# -gt 0 ] || set -- on:1:1 on:2:1 on:3:1 reverse:3:1 on:2:0 on:3:0 reverse:3:0

# run LABEL MODE THREADS OVERLAP: one recording
run()
{
	cp --sparse=always "$PRISTINE" "$OUT/sd.img"
	"$MDT" --headless --no-alsa --no-mlock --port $CONTROL --sd "$OUT/sd.img" \
		--null-period 480:48000 --idle-dsp off --null-manual --audio-threads $3 --audio-overlap $4 \
		--audio-split $SPLIT --audio-item $ITEM --audio-gate $GATE \
		--record "$OUT/$1.wav" > "$OUT/$1.log" 2>&1 &
	sleep 6
	python3 - $CONTROL $2 >> "$OUT/$1.log" <<'EOF'
import socket, sys, time
port = int(sys.argv[1]); mode = sys.argv[2]
s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); s.settimeout(5)
addr = ('127.0.0.1', port)
def ctl(c):
    s.sendto(c.encode(), addr)
    while True:
        d, _ = s.recvfrom(65535); t = d.decode(errors='replace')
        if not t.startswith('vmidi '): return t
def step(n):			# n periods, then wait until rendered
    ctl('audiostep %d' % n)
    while not ctl('audiostep').startswith('steps=0 '):
        time.sleep(0.02)
step(50)
print(ctl('dexed init 0'))
print(ctl('dexed split 0 %s' % mode))
# the init voice as an FM sound: operator n (1..6) at (6 - n) * 21
def op(n, param, v): ctl('dexed data 0 %d %d' % ((6 - n) * 21 + param, v))
for n, level in ((1, 99), (2, 72), (3, 90), (4, 66), (5, 60), (6, 55)):
    op(n, 16, level)		# output level
    op(n, 3, 60)		# release rate
op(2, 18, 3); op(3, 18, 2); op(5, 18, 5)	# coarse frequencies
op(1, 14, 2)			# amp mod sensitivity
for a, v in ((135, 6), (137, 30), (139, 15), (140, 20), (143, 3)):
    ctl('dexed data 0 %d %d' % (a, v))	# feedback, LFO speed, pitch / amp mod depth, pitch mod sensitivity
step(10)
notes = list(range(36, 84, 3))	# 16
for n in notes:
    ctl('dexed note 0 %d 100' % n)
step(30)			# 0.3 s (the scheduler has sorted the split)
print(ctl('dexed 0'))
print(ctl('audiothreads'))
step(70)
for n in notes[:4]:
    ctl('dexed note 0 %d 0' % n)
for n in (85, 88, 91, 94, 97):	# the fifth steals the oldest voice
    ctl('dexed note 0 %d 90' % n)
step(100)
for n in notes + [85, 88, 91, 94, 97]:
    ctl('dexed note 0 %d 0' % n)
step(400)			# 4 s of release
print(ctl('dexed 0'))
EOF
	"$PORT/tools/mdtctl.py" --host 127.0.0.1 --port $CONTROL quit >/dev/null 2>&1 || true
	wait
}

# compare A B: identical samples (after the WAV header), else the largest difference
compare()
{
	python3 - "$OUT/$1.wav" "$OUT/$2.wav" <<'EOF'
import sys, array
def load(p):
    a = array.array('h'); a.frombytes(open(p, 'rb').read()[44:]); return a
a = load(sys.argv[1]); b = load(sys.argv[2])
n = min(len(a), len(b))
diff = [abs(a[i] - b[i]) for i in range(n)]
peak = max((abs(v) for v in a), default=0)
print('blocks %d / %d, peak %d,' % (len(a) // 256, len(b) // 256, peak), end=' ')
if peak == 0:
    print('silent'); sys.exit(1)
if len(a) == len(b) and not any(diff):
    print('identical'); sys.exit(0)
first = next((i for i in range(n) if diff[i]), None)
print('first difference at block', None if first is None else first // 256,
      'differing samples', sum(1 for d in diff if d), 'max abs diff', max(diff, default=0)); sys.exit(1)
EOF
}

failed=0
run dexed-off off 1 1
for case in "$@"; do
	mode=${case%%:*}; rest=${case#*:}; threads=${rest%%:*}; overlap=${rest#*:}
	label="dexed-$mode-t$threads-o$overlap"
	run "$label" $mode $threads $overlap
	status=$(grep '^dexed=0 ' "$OUT/$label.log" | tail -2 | head -1)	# with the chord held
	final=$(grep '^dexed=0 ' "$OUT/$label.log" | tail -1)
	stats=$(grep '^threads=' "$OUT/$label.log" | tail -1)
	joins=$(echo "$stats" | sed -n 's/.* joins_helper=\([0-9]*\).*/\1/p')
	splits=$(echo "$stats" | sed -n 's/.* split_blocks=\([0-9]*\).*/\1/p')
	info="$(echo "$status" | sed 's/.* \(parts=[^ ]*\).*/\1/') split_blocks=$splits joins_helper=$joins"
	if ! echo "$status" | grep -q " split=$mode " || ! echo "$status" | grep -q ' parts=16/16 '; then
		echo "FAIL dexed_split: $label: not split=$mode with 16 parts ($status)"
		failed=1
	elif ! echo "$final" | grep -q ' guard=0 '; then
		echo "FAIL dexed_split: $label: a part wrote past its scratch ($final)"
		failed=1
	elif [ $threads -gt 1 ] && [ "$SPLIT$ITEM$GATE" = 000 ] \
		&& { [ "${splits:-0}" -lt 1 ] || [ "${joins:-0}" -lt 1 ]; }; then
		echo "FAIL dexed_split: $label: not split by the scheduler ($stats)"
		failed=1
	elif compare dexed-off "$label"; then
		echo "PASS dexed_split: off = $mode, $threads threads, overlap $overlap ($info)"
	else
		echo "FAIL dexed_split: off != $label (logs: $OUT)"
		failed=1
	fi
done
exit $failed
