#!/bin/sh
# The idle gate (CHostAudio::SetIdle(), port/LINUX_BUILD_PLAN.md "Idle DSP"),
# with 2 s instead of 30 and 480-frame periods (the overlap's bursts): after
# silence the graph stops (gated blocks counted, no rendered block more);
# queries leave it idle; a note through a virtual MIDI device wakes it within
# a period and sounds; a held note and its decaying tail keep it awake (the
# gate only after 2 s without a block above the threshold); a playing
# sequencer keeps it awake (MIDI Start / Stop: the pristine performance's
# song, its reverb tail takes a while below the threshold); a control command that may
# change sound wakes it; idle_dsp off renders every block.
#   tests/host/idle_dsp.sh
#   MDT_TEST_PORT=5169 MDT_AUDIO_THREADS=1 tests/host/idle_dsp.sh
set -e
HERE="$(dirname "$(readlink -f "$0")")"
PORT="$HERE/../.."
CONTROL=${MDT_TEST_PORT:-5100}
. "$HERE/pristine.sh"	# MDT, PRISTINE, IMAGES
OUT="$IMAGES/idle_dsp"
mkdir -p "$OUT"
cp --sparse=always "$PRISTINE" "$OUT/sd.img"
"$MDT" --headless --no-alsa --no-mlock --port $CONTROL --sd "$OUT/sd.img" \
	--null-period ${MDT_NULL_PERIOD:-480:48000} --idle-dsp 2 > "$OUT/mdt.log" 2>&1 &
sleep 6
set +e
python3 - $CONTROL <<'EOF'
import socket, sys, time
port = int(sys.argv[1])
s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); s.settimeout(5)
addr = ('127.0.0.1', port)
def ctl(c):
    s.sendto(c.encode(), addr)
    while True:
        d, _ = s.recvfrom(65535); t = d.decode(errors='replace')
        if not t.startswith('vmidi '): return t
def state(c='idle_dsp'):
    return {k: float(v) for k, v in (kv.split('=', 1) for kv in ctl(c).split() if '=' in kv)
            if v.replace('.', '', 1).lstrip('-').isdigit()}
def send(*msgs):
    ctl('vmidi send ' + ''.join('%02X%02X%02X%02X' % ((st >> 4) if st < 0xF0 else 0xF, st, a, b)
                                for st, a, b in msgs))
failed = 0
def check(ok, what):
    global failed
    print(('PASS' if ok else 'FAIL') + ' idle_dsp: ' + what)
    if not ok: failed = 1
def wait_idle(timeout=10):
    end = time.time() + timeout
    while time.time() < end:
        if state()['idle'] == 1: return True
        time.sleep(0.1)
    return False

ctl('vmidi attach Test Keys')

# 1. silence: gated, the graph not rendered, queries keep it idle
check(wait_idle(), 'gated after 2 s of silence')
a = state(); ctl('status'); ctl('seq'); ctl('ping'); time.sleep(1); b = state()
check(b['idle'] == 1 and b['rendered'] == a['rendered'] and b['gated'] - a['gated'] >= 300,
      'stays gated, no block rendered in 1 s (gated +%d, rendered +%d)'
      % (b['gated'] - a['gated'], b['rendered'] - a['rendered']))

# 2. a note wakes it within a period and sounds; held, it stays awake
send((0x90, 60, 110))
time.sleep(0.3); c = state()
period_us = 1e6 * 480 / 48000
check(c['wakes'] == b['wakes'] + 1 and c['idle'] == 0 and c['wake_us'] <= period_us + 3000,
      'a note wakes it (wake_us %d, a period is %d us)' % (c['wake_us'], period_us))
check(c['peak'] > 100, 'the note sounds (peak %d)' % c['peak'])
awake = True
for i in range(8):			# 4 s held
    time.sleep(0.5); d = state(); awake = awake and d['idle'] == 0 and d['peak'] > 1
check(awake, 'a held note keeps it awake (4 s)')

# 3. the tail keeps it awake until 2 s below the threshold
send((0x80, 60, 0))
loud_at = time.time(); gated_at = None
end = time.time() + 30
while time.time() < end:
    time.sleep(0.1); e = state()
    if e['peak'] > e['threshold']: loud_at = time.time()
    if e['idle'] == 1: gated_at = time.time(); break
check(gated_at is not None and gated_at - loud_at >= 1.9,
      'the tail keeps it awake: gated %.1f s after the last loud block' % ((gated_at or 0) - loud_at))

# 4. a playing sequencer keeps it awake (MIDI Start), then Stop: gated again
# after the tails. First with the threshold above any peak: only the
# sequencer (seq_any_running()) can keep it awake
ctl('idle_dsp threshold 40000')
send((0xFA, 0, 0)); time.sleep(0.3)
running = state('seq').get('running')
awake = True
for i in range(8):
    time.sleep(0.5); awake = awake and state()['idle'] == 0
check(running == 1 and awake, 'a running sequencer keeps it awake, its sound not counted (running=%s, 4 s)' % running)
ctl('idle_dsp threshold 1')
awake = True
for i in range(4):
    time.sleep(0.5); awake = awake and state()['idle'] == 0
check(awake, 'a running sequencer keeps it awake (2 s more)')
send((0xFC, 0, 0)); time.sleep(0.3)
stop = time.time()
check(state('seq').get('running') == 0 and wait_idle(60),
      'gated again after Stop and the tails (%.1f s)' % (time.time() - stop))

# 5. timing clock alone does not wake it; a control command that may change sound does
f = state()
for i in range(20): send((0xF8, 0, 0)); time.sleep(0.02)
g = state()
check(g['idle'] == 1 and g['wakes'] == f['wakes'], 'MIDI clock does not wake it')
ctl('plugin list'); time.sleep(0.2)
check(state()['wakes'] == g['wakes'] + 1, 'a control command wakes it')
check(wait_idle(), 'gated again')

# 6. off: every block renders; on again: gated after 2 s
ctl('idle_dsp off'); h = state(); time.sleep(3); i = state()
check(i['idle'] == 0 and i['rendered'] - h['rendered'] >= 250 and i['gated'] == h['gated'],
      'idle_dsp off: rendered (+%d in 3 s), not gated' % (i['rendered'] - h['rendered']))
ctl('idle_dsp 2')
check(wait_idle(), 'idle_dsp 2: gated again')
print(ctl('idle_dsp'))
sys.exit(failed)
EOF
result=$?
"$PORT/tools/mdtctl.py" --host 127.0.0.1 --port $CONTROL quit >/dev/null 2>&1 || true
wait
exit $result
