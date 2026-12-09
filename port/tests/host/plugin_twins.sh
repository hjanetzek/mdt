#!/bin/sh
# Two slots with the same plugin (default Resonator: AMYboard's modal_res,
# port/PLUGIN_PLAN_RINGS.md): independent instances (all state in the
# instance), so the same events give the same output. Slots 0 and 1 get the
# plugin, the same settings and, within one period of the stopped null
# output (--null-manual), the same notes; for 40 windows of 10 periods the
# two slots' statistics (peak and brightness of the left output, "plugin
# peak S") must be equal, while 3 audio threads render the slots
# concurrently and split their parts (thresholds 0). Then a note on slot 0
# alone must leave slot 1 silent.
#   MDT_TEST_PORT=5162 tests/host/plugin_twins.sh
#   MDT_TWIN_PLUGIN=J6 MDT_AUDIO_THREADS=1 tests/host/plugin_twins.sh
set -e
HERE="$(dirname "$(readlink -f "$0")")"
PORT="$HERE/../.."
CONTROL=${MDT_TEST_PORT:-5100}
PLUGIN=${MDT_TWIN_PLUGIN:-Resonator}
THREADS=${MDT_AUDIO_THREADS:-3}
. "$HERE/pristine.sh"	# MDT, PRISTINE, IMAGES
OUT="$IMAGES/twins"
mkdir -p "$OUT"
cp --sparse=always "$PRISTINE" "$OUT/sd.img"
"$MDT" --headless --no-alsa --no-mlock --port $CONTROL --sd "$OUT/sd.img" \
	--null-period 480:48000 --idle-dsp off --null-manual --audio-threads $THREADS \
	--audio-split 0 --audio-item 0 --audio-gate 0 > "$OUT/twins.log" 2>&1 &
sleep 6
set +e
python3 - $CONTROL $PLUGIN <<'EOF'
import socket, sys, time
port = int(sys.argv[1]); plugin = sys.argv[2]
s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); s.settimeout(5)
addr = ('127.0.0.1', port)
def ctl(c):
    s.sendto(c.encode(), addr)
    while True:
        d, _ = s.recvfrom(65535); t = d.decode(errors='replace')
        if not t.startswith('vmidi '): return t
def step(n):
    ctl('audiostep %d' % n)
    while not ctl('audiostep').startswith('steps=0 '):
        time.sleep(0.02)
step(20)
for slot in (0, 1):
    print(ctl('plugin select %d %s' % (slot, plugin)))
    if plugin == 'Resonator':
        print(ctl('plugin bg %d sync' % slot))
        print(ctl('plugin param %d Model 2' % slot))	# String (a swap first)
        print(ctl('plugin param %d Stereo 1' % slot))
step(40)
for slot in (0, 1):
    ctl('plugin peak %d' % slot)
failed = 0
chords = ((48, 55, 60, 64), (50, 57, 62, 65), (43, 59, 62, 67))
for w in range(40):
    if w % 10 == 0:
        for n in chords[(w // 10) % 3]:
            for slot in (0, 1):
                ctl('plugin note %d %d %d' % (slot, n, 70 + (n % 5) * 8))
    if w == 25:
        for slot in (0, 1):
            print(ctl('plugin param %d Model 0' % slot))	# Modal, swapped while ringing
    step(10)
    a, b = ctl('plugin peak 0'), ctl('plugin peak 1')
    if a != b:
        print('window %d: slot 0 %s, slot 1 %s' % (w, a, b)); failed = 1
    elif w % 10 == 1:
        print('window %d: %s (both)' % (w, a))
print(ctl('plugin 0')); print(ctl('plugin 1'))
print(ctl('audiothreads'))
# independent: slot 0 alone
step(300)
ctl('plugin peak 1')
ctl('plugin note 0 60 110')
step(20)
p0, p1 = ctl('plugin peak 0'), ctl('plugin peak 1')
print('slot 0 alone: %s, slot 1: %s' % (p0, p1))
if not p1.startswith('peak=0 ') or p0.startswith('peak=0 '):
    failed = 1
for slot in (0, 1):
    if ' guard=0 ' not in ctl('plugin %d' % slot) + ' ':
        print('guard hit in slot', slot); failed = 1
sys.exit(failed)
EOF
result=$?
"$PORT/tools/mdtctl.py" --host 127.0.0.1 --port $CONTROL quit >/dev/null 2>&1 || true
wait
if [ $result = 0 ]; then
	echo "PASS plugin_twins: two $PLUGIN slots equal, $THREADS threads"
else
	echo "FAIL plugin_twins: $PLUGIN (log: $OUT/twins.log)"
fi
exit $result
