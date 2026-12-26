#!/bin/sh
# The idle gate and the WAV recorder (UI.cpp startWavRecording(): the master
# output through record_queue_l / _r): while a recording runs the gate stays
# open (port/host/core/hostapp.cpp: wav_recording_active() wakes it like a
# running sequencer), so silence is recorded too. Gated after 2 s, the
# recorder page, recording started, 3 s of silence, a chord for 2 s, 2 s of
# release, stopped: the WAV holds about 7 s (it lost the silent time while
# the gate was closed), and no block was gated during the recording.
#   MDT_TEST_PORT=5187 tests/host/idle_record.sh
set -e
HERE="$(dirname "$(readlink -f "$0")")"
PORT="$HERE/../.."
CONTROL=${MDT_TEST_PORT:-5100}
. "$HERE/pristine.sh"	# MDT, PRISTINE, IMAGES
OUT="$IMAGES/idle_record"
mkdir -p "$OUT"
fresh_sd "$OUT/sd"
"$MDT" --headless --no-alsa --no-mlock --port $CONTROL --sd "$OUT/sd" \
	--null-period ${MDT_NULL_PERIOD:-128:48000} --idle-dsp 2 > "$OUT/mdt.log" 2>&1 &
MDTPID=$!
sleep 6
set +e
python3 - $CONTROL "$OUT/sd" <<'EOF'
import glob, os, socket, struct, sys, time
port, sd = int(sys.argv[1]), sys.argv[2]
s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); s.settimeout(5)
def ctl(c):
    s.sendto(c.encode(), ('127.0.0.1', port))
    while True:
        d, _ = s.recvfrom(65535); t = d.decode(errors='replace')
        if not t.startswith('vmidi '): return t
def state():
    return {k: float(v) for k, v in (kv.split('=', 1) for kv in ctl('idle_dsp').split() if '=' in kv)
            if v.replace('.', '', 1).lstrip('-').isdigit()}
failed = 0
def check(ok, what):
    global failed
    print(('PASS' if ok else 'FAIL') + ' idle_record: ' + what)
    if not ok: failed = 1

end = time.time() + 10
while time.time() < end and state()['idle'] != 1: time.sleep(0.1)
check(state()['idle'] == 1, 'gated before the recording')
before = set(glob.glob(os.path.join(sd, '**', '*.wav'), recursive=True) + glob.glob(os.path.join(sd, '**', '*.WAV'), recursive=True))
ctl('go UI_func_recorder'); time.sleep(0.5)
ctl('inject push r'); time.sleep(0.3)
g0 = state()['gated']
time.sleep(3)
for n in (60, 64, 67): ctl('dexed note 0 %d 100' % n)
time.sleep(2)
for n in (60, 64, 67): ctl('dexed note 0 %d 0' % n)
time.sleep(2)
g1 = state()['gated']
ctl('inject push r'); time.sleep(1.5)
check(g1 == g0, 'no block gated while recording (gated +%d)' % (g1 - g0))
after = set(glob.glob(os.path.join(sd, '**', '*.wav'), recursive=True) + glob.glob(os.path.join(sd, '**', '*.WAV'), recursive=True))
new = sorted(after - before) or sorted(after, key=os.path.getmtime)[-1:]
dur = 0.0
if new:
    data = open(new[-1], 'rb').read()
    rate, = struct.unpack('<I', data[24:28]); ch, = struct.unpack('<H', data[22:24]); bits, = struct.unpack('<H', data[34:36])
    i = data.find(b'data')
    size = len(data) - (i + 8) if i >= 0 else 0
    dur = size / (rate * ch * bits / 8) if rate else 0
check(bool(new) and dur >= 6.7, 'the WAV holds the silence too: %.2f s (expected about 7)' % dur)
sys.exit(failed)
EOF
r=$?
"$PORT/tools/mdtctl.py" --host 127.0.0.1 --port $CONTROL quit >/dev/null 2>&1 || kill $MDTPID 2>/dev/null
wait $MDTPID 2>/dev/null
exit $r
