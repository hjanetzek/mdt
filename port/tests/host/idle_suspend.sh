#!/bin/sh
# Level 2 of the idle gate (CHostAudio::SetSuspend(), port/LINUX_BUILD_PLAN.md
# "Idle DSP"), on the null output (480-frame periods) with the gate after 1 s
# and the suspend after 2 s: the output suspends; a note through a virtual
# MIDI device restarts it and sounds, a short note (on and off at once) too;
# a control command restarts it; 20 suspend / restart cycles without a hang,
# with the audio blocks in use back where they were; suspend off keeps it
# running (gated only).
#   tests/host/idle_suspend.sh
#   MDT_TEST_PORT=5169 MDT_AUDIO_THREADS=1 tests/host/idle_suspend.sh
set -e
HERE="$(dirname "$(readlink -f "$0")")"
PORT="$HERE/../.."
CONTROL=${MDT_TEST_PORT:-5100}
. "$HERE/pristine.sh"	# MDT, PRISTINE, IMAGES
OUT="$IMAGES/idle_suspend"
mkdir -p "$OUT"
cp --sparse=always "$PRISTINE" "$OUT/sd.img"
"$MDT" --headless --no-alsa --no-mlock --port $CONTROL --sd "$OUT/sd.img" \
	--null-period ${MDT_NULL_PERIOD:-480:48000} --idle-dsp 1 --idle-suspend 2 > "$OUT/mdt.log" 2>&1 &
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
    return {k: v for k, v in (kv.split('=', 1) for kv in ctl(c).split() if '=' in kv)}
def num(d, k): return float(d[k])
def send(*msgs):
    ctl('vmidi send ' + ''.join('%02X%02X%02X%02X' % (st >> 4, st, a, b) for st, a, b in msgs))
failed = 0
def check(ok, what):
    global failed
    print(('PASS' if ok else 'FAIL') + ' idle_suspend: ' + what)
    if not ok: failed = 1
def wait_level(level, timeout=30):
    end = time.time() + timeout
    while time.time() < end:
        if state()['level'] == level: return True
        time.sleep(0.1)
    return False

ctl('vmidi attach Test Keys')
check(wait_level('suspended'), 'suspended after the idle time')
mem0 = num(state('mdtstats'), 'mem')
a = state(); time.sleep(1); b = state()
check(b['level'] == 'suspended' and b['gated'] == a['gated'] and b['rendered'] == a['rendered'],
      'suspended: no block at all in 1 s')

# a note restarts it and sounds
send((0x90, 60, 110)); time.sleep(0.3); c = state()
check(c['level'] == 'active' and num(c, 'restart_us') > 0 and num(c, 'peak') > 100,
      'a note restarts it and sounds (restart_us %s, peak %s)' % (c['restart_us'], c['peak']))
send((0x80, 60, 0))
check(wait_level('suspended'), 'suspended again')

# a short note: on and off in one message burst, while suspended
send((0x90, 64, 110), (0x80, 64, 0)); time.sleep(0.3); d = state()
check(num(d, 'peak') > 100, 'a short note sounds after the restart (peak %s)' % d['peak'])
check(wait_level('suspended'), 'suspended again')

# a control command restarts it
ctl('plugin list'); time.sleep(0.2)
check(state()['level'] != 'suspended', 'a control command restarts it')

# 20 cycles
ok = True; peaks = []
for i in range(20):
    ok = ok and wait_level('suspended')
    send((0x90, 60 + i % 12, 100)); time.sleep(0.15)
    send((0x80, 60 + i % 12, 0)); time.sleep(0.1)
    e = state(); peaks.append(int(e['peak'])); ok = ok and e['level'] != 'suspended'
check(ok and min(peaks) > 100, '20 cycles: restarted, each note sounds (lowest peak %d)' % min(peaks))
check(wait_level('suspended'), 'suspended after the cycles')
f = state(); mem1 = num(state('mdtstats'), 'mem')
check(mem1 == mem0, 'audio blocks in use: %d before, %d after' % (mem0, mem1))
print(ctl('idle_dsp'))

# suspend off: gated, not suspended
ctl('idle_dsp suspend off')
ctl('plugin list'); time.sleep(4)
g = state()
check(g['level'] == 'gated' and g['suspends'] == f['suspends'], 'suspend off: gated only (%s)' % g['level'])
sys.exit(failed)
EOF
result=$?
"$PORT/tools/mdtctl.py" --host 127.0.0.1 --port $CONTROL quit >/dev/null 2>&1 || true
wait
exit $result
