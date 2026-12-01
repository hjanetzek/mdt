#!/bin/sh
# Plugin voice parts (MDT_PLUGIN_API 3, port/PER_VOICE_PLAN.md step 2): a J6
# chord rendered with the plugin's render() ("plugin split 0 off"), with its
# voice parts in order ("on": begin, part 0..5, mix) and in reverse order
# ("reverse": part 5..0) must give identical recordings: the parts write only
# their own voice and scratch, the mix sums in voice order. Two cases: the
# arpeggiator off (six parts) and on (one part, inline). The chord is struck
# while the null output stands still (--null-manual), held 2 s, then 5 s of
# release (J6 turns silent a second after its last voice). The scratch's
# guard floats must stay untouched (guard=0 in the slot's status).
#   tests/host/plugin_split.sh [MODE ...]       default: on reverse (against off)
#   MDT_TEST_PORT=5153 MDT_AUDIO_THREADS=3 tests/host/plugin_split.sh
# A difference prints the largest one in 16-bit samples.
set -e
HERE="$(dirname "$(readlink -f "$0")")"
PORT="$HERE/../.."
CONTROL=${MDT_TEST_PORT:-5100}
THREADS=${MDT_AUDIO_THREADS:-1}
IMAGES="$HERE/build"
OUT="$IMAGES/split"
mkdir -p "$OUT"
if [ ! -f "$IMAGES/pristine.img" ] || [ -n "$(find "$PORT/../MicroDexed-touch/addon/SD" -newer "$IMAGES/pristine.img" | head -1)" ]; then
	"$PORT/tools/mksdimage.sh" "$IMAGES/pristine.img" >/dev/null
fi
[ $# -gt 0 ] || set -- on reverse

# run LABEL MODE ARP: one recording
run()
{
	cp --sparse=always "$IMAGES/pristine.img" "$OUT/sd.img"
	"${MDT:-$PORT/host/build/mdt}" --headless --no-alsa --no-mlock --port $CONTROL --sd "$OUT/sd.img" \
		--null-period 480:48000 --null-manual --audio-threads $THREADS \
		--record "$OUT/$1.wav" > "$OUT/$1.log" 2>&1 &
	sleep 6
	python3 - $CONTROL $2 $3 >> "$OUT/$1.log" <<'EOF'
import socket, sys, time
port = int(sys.argv[1]); mode = sys.argv[2]; arp = int(sys.argv[3])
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
print(ctl('plugin select 0 J6'))
print(ctl('plugin split 0 %s' % mode))
print(ctl('plugin param 0 Arp %d' % arp))
print(ctl('plugin param 0 Chorus 2'))	# the chorus on (both lines)
step(10)
for n in (48, 55, 60, 64, 67, 70):
    ctl('plugin note 0 %d 110' % n)
step(200)			# 2 s
print(ctl('plugin 0'))
for n in (48, 55, 60, 64, 67, 70):
    ctl('plugin note 0 %d 0' % n)
print(ctl('plugin param 0 Arp 0'))
step(500)			# 5 s of release
print(ctl('plugin 0'))
EOF
	"$PORT/tools/mdtctl.py" --host 127.0.0.1 --port $CONTROL quit >/dev/null 2>&1 || true
	wait
}

# compare A B: identical samples (after the WAV header), else the largest difference
compare()
{
	python3 - "$OUT/$1.wav" "$OUT/$2.wav" <<'EOF'
import sys, array, math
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
for arp in 0 1; do
	run "off-arp$arp" off $arp
	for mode in "$@"; do
		run "$mode-arp$arp" $mode $arp
		status=$(grep '^slot=0 ' "$OUT/$mode-arp$arp.log" | tail -2 | head -1)	# with the chord held
		if ! echo "$status" | grep -q " split=$mode "; then
			echo "FAIL plugin_split: $mode, arp $arp: the slot doesn't report split=$mode ($status)"
			failed=1
		elif ! grep '^slot=0 ' "$OUT/$mode-arp$arp.log" | tail -1 | grep -q ' guard=0'; then
			echo "FAIL plugin_split: $mode, arp $arp: a part wrote past its scratch ($(grep '^slot=0 ' "$OUT/$mode-arp$arp.log" | tail -1))"
			failed=1
		elif compare "off-arp$arp" "$mode-arp$arp"; then
			echo "PASS plugin_split: off = $mode, arp $arp, $THREADS threads ($(echo "$status" | sed 's/.* \(parts=[^ ]*\).*/\1/'))"
		else
			echo "FAIL plugin_split: off != $mode, arp $arp (logs: $OUT)"
			failed=1
		fi
	done
done
exit $failed
