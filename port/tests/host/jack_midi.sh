#!/bin/sh
# JACK MIDI (linux/jackmidi.h, port/LINUX_BUILD_PLAN.md "JACK MIDI") against
# a private PipeWire server (its own runtime directory and configuration,
# the dummy driver at 48 kHz, 128-frame periods; the user's PipeWire and
# JACK are not touched) with MDT as its JACK client, driven by
# jack_midi_client.c (compiled here):
#  - the device "JACK MIDI" is there only while a port is connected
#  - --jack-midi-connect auto connects a physical MIDI capture port
#    registered after MDT started, also while the idle suspend holds (the
#    client stays active then)
#  - latency: a note at frame f of a period sounds in the next period
#    (period - f + the synth's attack), at 128 and 256 frames
#  - SysEx: 4000 bytes pass, 9000 are dropped (the limit, 8192)
#  - the idle gate: timing clock doesn't wake it, a note does and sounds
#  - midi_out: the sequencer's tracks to the USB devices (seq dest usb 5),
#    started by MIDI Start from JACK, arrive at the client
#  - the idle suspend with midi_in connected: the client stays active (the
#    output paused), a note wakes it and sounds
#  - the idle suspend without: the client is deactivated, its midi_out
#    connection is made again, the device stays (no gone / connected)
#  - a stream of notes, CCs and bends: nothing dropped
#   tests/host/jack_midi.sh
#   MDT_TEST_PORT=5179 tests/host/jack_midi.sh
# Skipped (exit 0) without pipewire, a C compiler or an MDT built with JACK.
set -e
HERE="$(dirname "$(readlink -f "$0")")"
PORT="$HERE/../.."
CONTROL=${MDT_TEST_PORT:-5100}
. "$HERE/pristine.sh"	# MDT, PRISTINE, IMAGES
if ! command -v pipewire >/dev/null || ! command -v pw-metadata >/dev/null || ! command -v cc >/dev/null \
   || ! "$MDT" --help 2>&1 | grep -q -- '--jack-midi '; then
	echo "SKIP jack_midi: needs pipewire, pw-metadata, cc and an MDT built with JACK"
	exit 0
fi
OUT="$IMAGES/jack_midi"
mkdir -p "$OUT"
cc -O2 -Wall -o "$OUT/jack_midi_client" "$HERE/jack_midi_client.c" -ljack -lm
cp --sparse=always "$PRISTINE" "$OUT/sd.img"

# the private server: a short runtime directory (a socket path has at most
# 107 bytes), a configuration of its own (no user drop-ins, no D-Bus)
RUN=$(mktemp -d /tmp/mdt-pw.XXXXXX)
mkdir -p "$RUN/conf" "$RUN/xdg"
sed 's/^context.properties = {/context.properties = {\n    support.dbus = false\n    module.x11.bell = false\n    module.jackdbus-detect = false\n    module.portal = false\n    default.clock.rate = 48000\n    default.clock.quantum = 128\n    default.clock.min-quantum = 32\n    default.clock.max-quantum = 1024/' \
	/usr/share/pipewire/pipewire.conf > "$RUN/conf/pipewire.conf"
cp /usr/share/pipewire/client.conf /usr/share/pipewire/jack.conf "$RUN/conf/"
export PIPEWIRE_RUNTIME_DIR="$RUN" XDG_RUNTIME_DIR="$RUN" PIPEWIRE_CONFIG_DIR="$RUN/conf" \
	XDG_CONFIG_HOME="$RUN/xdg" PIPEWIRE_REMOTE=pipewire-0 JACK_NO_START_SERVER=1
unset DBUS_SESSION_BUS_ADDRESS PIPEWIRE_QUANTUM PIPEWIRE_LATENCY
pipewire > "$OUT/pipewire.log" 2>&1 &
PW=$!
cleanup () { kill $PW 2>/dev/null; wait $PW 2>/dev/null; rm -rf "$RUN"; }
trap cleanup EXIT
sleep 1

CHECKS=$(cat <<'EOF'
import re, socket, subprocess, sys, time
port, client, log, phase = int(sys.argv[1]), sys.argv[2], sys.argv[3], sys.argv[4]
s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); s.settimeout(5)
addr = ('127.0.0.1', port)
def ctl(c):
    s.sendto(c.encode(), addr)
    while True:
        d, _ = s.recvfrom(65535); t = d.decode(errors='replace')
        if not t.startswith('vmidi '): return t
def kv(text):
    return {k: v for k, v in (x.split('=', 1) for x in text.split() if '=' in x)}
def idle(): return {k: float(v) for k, v in kv(ctl('idle_dsp')).items() if re.match(r'^-?[\d.]+$', v)}
def jack():
    line = [l for l in ctl('midi').splitlines() if l.startswith('jack ')][0]
    d = {k: int(v) for k, v in kv(line).items()}
    d['present'] = '(gone)' not in line
    return d
def run(*args, timeout=60):
    return subprocess.run([client] + list(args), capture_output=True, text=True, timeout=timeout).stdout
def vsend(*msgs):
    ctl('vmidi send ' + ''.join('%02X%02X%02X%02X' % ((st >> 4) if st < 0xF0 else 0xF, st, a, b)
                                for st, a, b in msgs))
def wait_for(pred, timeout=10):
    end = time.time() + timeout
    while time.time() < end:
        if pred(): return True
        time.sleep(0.1)
    return False
failed = 0
def check(ok, what):
    global failed
    print(('PASS' if ok else 'FAIL') + ' jack_midi: ' + what)
    if not ok: failed = 1

if phase == 'auto':
    # 1. no connection: no device
    a = jack()
    check(not a['present'], 'no device without a connection')

    # 2. auto: a physical capture port registered later is connected
    run('-p', '-N', 'send', '-w', '0.5', '903C64', '803C00')
    b = jack()
    check(b['in'] == a['in'] + 2 and 'mdt-jack-test:out -> microdexed-touch:midi_in' in open(log).read(),
          'auto connects a physical capture port registered later (in +%d)' % (b['in'] - a['in']))

    # 2b. auto: the idle suspend keeps the client active (its ports can be
    # connected), a capture port registered meanwhile is connected and wakes it
    ctl('idle_dsp 1'); ctl('idle_dsp suspend 2')
    check(wait_for(lambda: idle()['suspends'] >= 1, 10), 'suspended (auto: paused, not deactivated)')
    c = idle(); b = jack()
    run('-p', '-N', 'send', '-w', '0.5', '903C64', '803C00')
    d = idle(); e = jack()
    check(e['in'] == b['in'] + 2 and d['wakes'] > c['wakes'],
          'a capture port registered while suspended is connected, its note wakes MDT')
else:
    # 3. latency: a note at frame f of a period sounds in the next one, from
    # its start (period - f + Dexed's attack to -40 dBFS, ~10 frames), at 128
    # and 256 frames (two blocks: not at the block boundary inside the period)
    for quantum in (128, 256):
        subprocess.run(['pw-metadata', '-n', 'settings', '0', 'clock.force-quantum', str(quantum)],
                       capture_output=True)
        time.sleep(0.5)
        out = run('-g', '1000', 'latency', '8')
        pairs = [(int(o), int(l)) for o, l in re.findall(r'offset (\d+): latency (\d+) frames', out)]
        period = int(re.search(r'period (\d+) frames', out).group(1))
        check(period == quantum and len(pairs) == 8
              and all(period - o <= l <= period - o + 64 for o, l in pairs),
              'latency (offset, frames) %s, period %d: from the next period\'s start' % (pairs, period))
    subprocess.run(['pw-metadata', '-n', 'settings', '0', 'clock.force-quantum', '0'], capture_output=True)

    # 4. SysEx: up to 8192 bytes
    c = jack(); run('sysex', '4000'); d = jack()
    check(d['in'] == c['in'] + 1 and d['in_dropped'] == c['in_dropped'], 'SysEx of 4000 bytes passes')
    run('sysex', '9000'); e = jack()
    check(e['in_dropped'] == d['in_dropped'] + 1, 'SysEx of 9000 bytes dropped')

    # 5. the idle gate: clock doesn't wake, a note does
    check(wait_for(lambda: idle()['idle'] == 1), 'gated after 2 s')
    f = idle()
    run('send', '-w', '0.2', *(['F8'] * 20))
    g = idle()
    check(g['idle'] == 1 and g['wakes'] == f['wakes'], 'JACK MIDI clock does not wake it')
    run('send', '-w', '0.3', '903C6E', '803C00'); h = idle()
    check(h['wakes'] == g['wakes'] + 1 and h['peak'] > 100,
          'a JACK MIDI note wakes it and sounds (wake_us %d, peak %d)' % (h['wake_us'], h['peak']))

    # 6. midi_out: the sequencer's tracks to the USB devices, started from JACK
    for t in range(1, 25):
        ctl('seq track %d' % t); ctl('seq dest usb 5')
    out = run('send', '-w', '2', 'FA')
    run('send', '-w', '0.3', 'FC')
    notes = re.findall(r'recv 9[4]', out)
    check(len(notes) >= 4, 'midi_out: %d sequencer notes on channel 5 from MDT' % len(notes))

    # 7. suspend with midi_in connected: the client stays active, notes wake it
    check(wait_for(lambda: idle()['idle'] == 1, 60), 'gated again after the song')
    ctl('idle_dsp 1'); ctl('idle_dsp suspend 2')
    i = idle()
    out = run('-g', '6000', 'latency', '2')
    lat = [int(x) for x in re.findall(r'latency (\d+) frames', out)]
    j = idle()
    check(len(lat) == 2 and j['suspends'] >= i['suspends'] + 2,
          'suspended (paused, midi_in connected) and woken by JACK MIDI notes: latency %s, suspends +%d, '
          'resume_call_us %d' % (lat, j['suspends'] - i['suspends'], j['resume_call_us']))

    # 8. suspend with only midi_out connected: deactivated, the connection back
    logpos = len(open(log).read())
    listener = subprocess.Popen([client, '-o', 'send', '-w', '14'], stdout=subprocess.PIPE, text=True)
    time.sleep(0.5)
    ctl('plugin list')		# a wake: out of the pause of 7., suspends again (deactivated)
    time.sleep(0.2)
    k = idle()
    check(wait_for(lambda: idle()['suspends'] > k['suspends'], 8), 'suspended with only midi_out connected')
    time.sleep(1)
    ctl('vmidi attach Test Keys')
    vsend((0x90, 60, 100)); time.sleep(0.3); vsend((0x80, 60, 0))
    l = idle()
    check(l['idle'] == 0 or l['wakes'] > k['wakes'], 'restarted by a note from another device')
    ctl('idle_dsp suspend off')
    run('send', '-w', '2', 'FA'); run('send', '-w', '0.2', 'FC')	# Start from JACK: the listener gets the notes too
    tail = open(log).read()[logpos:]		# before the listener goes
    out = listener.communicate(timeout=30)[0]
    notes = re.findall(r'recv 9[4]', out)
    check(len(notes) >= 4 and 'gone' not in tail,
          'midi_out connected again after the restart (%d notes), the device stayed' % len(notes))
    ctl('vmidi detach')

    # 9. a stream: chords, CCs, bends for 5 s
    m = jack()
    run('stream', '5')
    n = jack()
    check(n['in'] - m['in'] >= 900 and n['in_dropped'] == m['in_dropped'],
          'a stream of %d events, none dropped' % (n['in'] - m['in']))
print(ctl('midi').splitlines()[0])
sys.exit(failed)
EOF
)

# MDT, the JACK client, with --jack-midi-connect CONNECT, then the checks of PHASE
check_mdt () {
	cp --sparse=always "$PRISTINE" "$OUT/sd.img"
	"$MDT" --headless --no-alsa --no-mlock --port $CONTROL --sd "$OUT/sd.img" --audio-driver jack \
		--jack-midi-connect $1 --idle-dsp 2 --idle-suspend off > "$OUT/mdt-$1.log" 2>&1 &
	MDTPID=$!
	sleep 6
	python3 -c "$CHECKS" $CONTROL "$OUT/jack_midi_client" "$OUT/mdt-$1.log" $2
	result=$?
	"$PORT/tools/mdtctl.py" --host 127.0.0.1 --port $CONTROL quit >/dev/null 2>&1 || true
	wait $MDTPID
	return $result
}

set +e
check_mdt auto auto; r1=$?
check_mdt none all; r2=$?
[ $r1 -eq 0 ] && [ $r2 -eq 0 ]
