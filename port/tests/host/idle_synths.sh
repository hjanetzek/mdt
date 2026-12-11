#!/bin/sh
# Idle synths skip rendering (port/LINUX_BUILD_PLAN.md "Silent engines skip
# rendering"): with no note playing, the engines' update() returns without
# rendering (Dexed, ePiano, Braids, Analog, Trio: no block; the granular
# engine through upstream's AUDIO_SILENCE_SKIP: audio_transmit_silence() /
# audio_silent_updates() in the port's AudioStream.cpp). Checked with
# audioprof's per object times (one render thread: audioprof times objects
# only then; idle gate off, 128-frame periods): every
# object of these types must average below LIMIT_NS at idle; then a Dexed
# chord (dexed init, dexed note) must make MicroDexed[0] render (above RENDER_NS), and
# after its release and retirement it must be back below LIMIT_NS.
#   tests/host/idle_synths.sh
#   MDT_TEST_PORT=5174 tests/host/idle_synths.sh
#   IDLE_LIMIT_NS (default 800: the ePiano's LFO runs on, about 0.5 us), IDLE_RENDER_NS (default 1500)
set -e
HERE="$(dirname "$(readlink -f "$0")")"
PORT="$HERE/../.."
CONTROL=${MDT_TEST_PORT:-5100}
. "$HERE/pristine.sh"	# MDT, PRISTINE, IMAGES
OUT="$IMAGES/idle_synths"
mkdir -p "$OUT"
cp --sparse=always "$PRISTINE" "$OUT/sd.img"
"$MDT" --headless --no-alsa --no-mlock --port $CONTROL --sd "$OUT/sd.img" \
	--null-period ${MDT_NULL_PERIOD:-128:48000} --idle-dsp off \
	--audio-threads 1 > "$OUT/mdt.log" 2>&1 &
sleep 6
set +e
python3 - $CONTROL ${IDLE_LIMIT_NS:-800} ${IDLE_RENDER_NS:-1500} <<'EOF'
import socket, sys, time
port = int(sys.argv[1]); limit = float(sys.argv[2]); render = float(sys.argv[3])
s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); s.settimeout(10)
addr = ('127.0.0.1', port)
def ctl(c):
    s.sendto(c.encode(), addr)
    while True:
        d, _ = s.recvfrom(1 << 20); t = d.decode(errors='replace')
        if not t.startswith('vmidi '): return t
TYPES = ('AudioSynthDexed', 'AudioSynthEPiano', 'AudioSynthBraids', 'AudioSynthAnalog',
         'AudioSynthTrio', 'AudioChromaticGranularPoly')
def profile(seconds):
    """per object: (type, name, updates, mean ns) of the TYPES"""
    ctl('audioprof start'); time.sleep(seconds); ctl('audioprof stop')
    rows = []
    for line in ctl('audioprof dump').splitlines():
        f = line.split()
        if len(f) >= 7 and f[0].isdigit() and f[1] in TYPES:
            rows.append((f[1], f[2], int(f[4]), float(f[5])))
    return rows
failed = 0
def check(ok, what):
    global failed
    print(('PASS' if ok else 'FAIL') + ' idle_synths: ' + what)
    if not ok: failed = 1

time.sleep(2)			# Dexed's half second of silence, the granular engine's 32 blocks
rows = profile(3)
for t in TYPES:
    mine = [r for r in rows if r[0] == t]
    worst = max(mine, key=lambda r: r[3]) if mine else None
    check(bool(mine) and all(r[2] > 0 for r in mine) and worst[3] < limit,
          'idle %s x%d: worst %s %.0f ns per update (limit %.0f)'
          % (t, len(mine), worst[1] if worst else '-', worst[3] if worst else 0, limit))

def dexed(rows):			# the busiest Dexed instance (the names may be a scheduler's table)
    d = [r for r in rows if r[0] == 'AudioSynthDexed']
    return max(r[3] for r in d) if d else 0
ctl('dexed init 0')		# the init voice: a short release (the performance's may ring for long)
time.sleep(1)
for n in (48, 52, 55, 60):
    ctl('dexed note 0 %d 100' % n)
ns = dexed(profile(1))
check(ns > render, 'a held Dexed chord renders: %.0f ns per update' % ns)
for n in (48, 52, 55, 60):
    ctl('dexed note 0 %d 0' % n)
end = time.time() + 15		# release, retirement, half a second of silence
while time.time() < end:
    ns = dexed(profile(1))
    if ns < limit: break
check(ns < limit, 'released and retired: %.0f ns per update (%s)' % (ns, ctl('dexed 0')))
sys.exit(failed)
EOF
result=$?
"$PORT/tools/mdtctl.py" --host 127.0.0.1 --port $CONTROL quit >/dev/null 2>&1 || true
wait
exit $result
