#!/bin/sh
# --jack-connect auto with playback ports that appear after MDT started (a
# NetJACK2 slave registers system:playback_N once its master is found), against
# a private PipeWire server (as tests/host/jack_midi.sh; the user's PipeWire and
# JACK are not touched), with jack_fake_playback.c (compiled here):
#  - MDT starts with no physical playback port: it logs that it waits
#  - two physical playback ports registered later (a stereo pair, 50 ms apart)
#    are connected, out_l and out_r one each (not both to the first)
#  - a note sounds through them
#  - the ports gone and registered again (a NetJACK2 master gone and back):
#    connected again, a note sounds
#   MDT_TEST_PORT=5181 tests/host/jack_late_playback.sh
# Skipped (exit 0) without pipewire, a C compiler or an MDT built with JACK.
set -e
HERE="$(dirname "$(readlink -f "$0")")"
PORT="$HERE/../.."
CONTROL=${MDT_TEST_PORT:-5100}
. "$HERE/pristine.sh"	# MDT, PRISTINE, IMAGES
if ! command -v pipewire >/dev/null || ! command -v cc >/dev/null \
   || ! "$MDT" --help 2>&1 | grep -q -- '--jack-connect'; then
	echo "SKIP jack_late_playback: needs pipewire, cc and an MDT built with JACK"
	exit 0
fi
OUT="$IMAGES/jack_late_playback"
mkdir -p "$OUT"
cc -O2 -Wall -o "$OUT/jack_fake_playback" "$HERE/jack_fake_playback.c" -ljack -lm
fresh_sd "$OUT/sd"

# the private server, as jack_midi.sh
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
MDTPID=
cleanup () { [ -n "$MDTPID" ] && kill $MDTPID 2>/dev/null; kill $PW 2>/dev/null; wait $PW 2>/dev/null; rm -rf "$RUN"; }
trap cleanup EXIT
sleep 1

"$MDT" --headless --no-alsa --no-mlock --port $CONTROL --sd "$OUT/sd" --audio-driver jack \
	--jack-connect auto --jack-midi off --idle-dsp off > "$OUT/mdt.log" 2>&1 &
MDTPID=$!
sleep 6

set +e
failed=0
check () { if [ "$1" = 0 ]; then echo "PASS jack_late_playback: $2"; else echo "FAIL jack_late_playback: $2"; failed=1; fi; }

grep -q "No physical playback ports (yet)" "$OUT/mdt.log"; check $? "MDT started without playback ports and waits"

# the late pair; a held note on Dexed 1 while the client listens
"$OUT/jack_fake_playback" -d 50 -t 10 > "$OUT/fake.out" 2>&1 &
FAKE=$!
sleep 1		# connected about 0.4 s after the ports (settling), then it listens 2 s
python3 - $CONTROL <<'EOF'
import socket, sys
s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); s.settimeout(3)
for c in ('dexed note 0 69 100',):
    s.sendto(c.encode(), ('127.0.0.1', int(sys.argv[1]))); s.recvfrom(4096)
EOF
wait $FAKE; r=$?
cat "$OUT/fake.out"
check $r "both late playback ports connected"
grep -q "out_l -> fake_playback:playback_1" "$OUT/mdt.log" && grep -q "out_r -> fake_playback:playback_2" "$OUT/mdt.log"
check $? "out_l to playback_1, out_r to playback_2 (not both to the first)"
peak=$(sed -n 's/^peak //p' "$OUT/fake.out")
python3 -c "import sys; sys.exit(0 if float('${peak:-0}') > 0.01 else 1)"; check $? "a note sounds through them (peak ${peak:-none})"

# the ports gone (the fake client ended: a NetJACK2 master gone) and registered
# again: MDT connects them again
n=$(grep -c "Physical playback ports appeared" "$OUT/mdt.log")
"$OUT/jack_fake_playback" -d 50 -t 10 > "$OUT/fake2.out" 2>&1 &
FAKE=$!
sleep 1
python3 - $CONTROL <<'EOF2'
import socket, sys
s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); s.settimeout(3)
for c in ('dexed note 0 69 0', 'dexed note 0 72 100'):
    s.sendto(c.encode(), ('127.0.0.1', int(sys.argv[1]))); s.recvfrom(4096)
EOF2
wait $FAKE; r=$?
cat "$OUT/fake2.out"
check $r "the ports registered again (master gone and back): connected again"
[ "$(grep -c "Physical playback ports appeared" "$OUT/mdt.log")" -gt "$n" ]; check $? "MDT logged the reconnection"
peak=$(sed -n 's/^peak //p' "$OUT/fake2.out")
python3 -c "import sys; sys.exit(0 if float('${peak:-0}') > 0.01 else 1)"; check $? "a note sounds after the reconnection (peak ${peak:-none})"

"$PORT/tools/mdtctl.py" --host 127.0.0.1 --port $CONTROL quit >/dev/null 2>&1 || true
wait $MDTPID; MDTPID=
exit $failed
