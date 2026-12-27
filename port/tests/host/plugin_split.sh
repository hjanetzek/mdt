#!/bin/sh
# Plugin voice parts (MDT_PLUGIN_API 3, port/PER_VOICE_PLAN.md steps 2 and 3):
# a J6 chord rendered with the plugin's render() ("plugin split 0 off", one
# thread: the reference) must give the same recording, sample for sample, as
# its voice parts serially ("on", one thread: begin, part 0..5, mix), split by
# the scheduler over 2 and 3 threads (each part its own work item, the join
# on the thread finishing the last; split, item and gate thresholds 0) and
# with the parts reversed ("reverse": the items taken from the other end,
# each item's parts 5..0), with the overlap on and off. Two cases: the
# arpeggiator off (six parts) and on (one part, inline: not split). The chord
# is struck while the null output stands still (--null-manual), held 2 s,
# then 5 s of release (J6 turns silent a second after its last voice). The
# scratch's guard floats must stay untouched (guard=0 in the slot's status);
# with the arpeggiator off and 2+ threads the scheduler must have split the
# slot and helpers must have run joins (audiothreads: split_tasks, joins_helper).
#   tests/host/plugin_split.sh [CASE ...]   CASE: MODE:THREADS:OVERLAP, default
#        on:1:1 on:2:1 on:3:1 reverse:3:1 on:2:0 on:3:0 reverse:3:0 (against off:1:1)
#   MDT_TEST_PORT=5155 tests/host/plugin_split.sh
#   MDT_AUDIO_SPLIT / MDT_AUDIO_ITEM / MDT_AUDIO_GATE: the thresholds (default 0)
# A difference prints the largest one in 16-bit samples.
#   MDT_SPLIT_PLUGIN=Resonator tests/host/plugin_split.sh: Resonator (AMYboard's
#        modal_res, port/PLUGIN_PLAN_RINGS.md) instead: a 4-note chord in
#        Poly notes mode, background() synchronous ("plugin bg 0 sync"), three
#        cases: Modal at polyphony 4 with a model change to String while it
#        rings and a second chord (4 parts: split; the swap's fade), Modal at
#        polyphony 1 (1 part: not split) and String+Reverb at polyphony 4 (the
#        reverb's tail). The slot must report silence (is_silent) at the end.
#   MDT_SPLIT_PLUGIN=Bazz MDT=host/build-bazz/mdt tests/host/plugin_split.sh: Bazz
#        (private builds only, tests/host/bazz.sh): no voice parts, so the
#        identity of render() whatever the slot's split mode and the threads:
#        the acid preset, a note and a second one over it (a slide), released
#        to silence.
#   MDT_SPLIT_PLUGIN=MD tests/host/plugin_split.sh: MD (amyx-vintage's md): no
#        voice parts, so the identity of render() whatever the split mode and
#        the threads: Shine On with its delay and reverb on, two legato keys,
#        a pitch bend (plugin API 5), released to silence.
#   MDT_SPLIT_PLUGIN=SM tests/host/plugin_split.sh: SM (amyx-vintage's sm): no
#        voice parts (a divide-down organ), so the identity of render()
#        whatever the split mode and the threads: Full Strings, a chord with
#        the bass, a pitch bend, the phaser, released to silence.
#   MDT_SPLIT_PLUGIN=MT tests/host/plugin_split.sh: MT (amyx-vintage's mt) on
#        a card with its test tape (the flute: mt_tapes.py --synth): no voice
#        parts, so the identity of render() whatever the split mode and the
#        threads: a chord on track A, the selector moved, a pitch bend,
#        released to silence.
#   MDT_SPLIT_PLUGIN=OB tests/host/plugin_split.sh: OB (the OB-Xf engine,
#        third-party/Synth_OB): poly16: Voices 16, the init patch with the LFO
#        on pitch and cutoff, resonance, velocity and unison detune, 16 notes,
#        then four released and three struck (stealing), a cutoff change;
#        uni8: Keys 1 (unison 8 per key) at Voices 16, two keys, then a third
#        (stealing 8), Voices 32 and a fourth. Both must end silent.
set -e
HERE="$(dirname "$(readlink -f "$0")")"
PORT="$HERE/../.."
CONTROL=${MDT_TEST_PORT:-5100}
SPLIT=${MDT_AUDIO_SPLIT:-0}
ITEM=${MDT_AUDIO_ITEM:-0}
GATE=${MDT_AUDIO_GATE:-0}
. "$HERE/pristine.sh"	# MDT, PRISTINE, IMAGES
OUT="$IMAGES/split"
mkdir -p "$OUT"
[ $# -gt 0 ] || set -- on:1:1 on:2:1 on:3:1 reverse:3:1 on:2:0 on:3:0 reverse:3:0
PLUGIN=${MDT_SPLIT_PLUGIN:-J6}
case "$PLUGIN" in
J6) VARIANTS="arp0 arp1" ;;	# the arpeggiator off (6 parts), on (1 part)
Resonator) VARIANTS="poly4 poly1 verb4" ;;
OB) VARIANTS="poly16 uni8" ;;
Bazz) VARIANTS="acid" ;;	# no parts: render() in every mode
MD) VARIANTS="shine" ;;		# no parts: render() in every mode
SM) VARIANTS="full" ;;		# no parts: render() in every mode
MT) VARIANTS="flute" ;;		# no parts: render() in every mode
*) echo "plugin_split: no cases for $PLUGIN" >&2; exit 1 ;;
esac

# run LABEL MODE VARIANT THREADS OVERLAP: one recording
run()
{
	fresh_sd "$OUT/sd"
	if [ "$PLUGIN" = MT ]; then	# its test tape on the card
		python3 "$PORT/../MicroDexed-touch/third-party/Synth_AMYX_Vintage/tools/mt_tapes.py" --synth "$OUT/sd/VINTAGE" --tapes flute >/dev/null
	fi
	"$MDT" --headless --no-alsa --no-mlock --port $CONTROL --sd "$OUT/sd" \
		--null-period 480:48000 --idle-dsp off --null-manual --audio-threads $4 --audio-overlap $5 \
		--audio-split $SPLIT --audio-item $ITEM --audio-gate $GATE \
		--record "$OUT/$1.wav" > "$OUT/$1.log" 2>&1 &
	sleep 6
	python3 - $CONTROL $2 $3 $PLUGIN >> "$OUT/$1.log" <<'EOF'
import socket, sys, time
port = int(sys.argv[1]); mode = sys.argv[2]; variant = sys.argv[3]; plugin = sys.argv[4]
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
print(ctl('plugin select 0 %s' % plugin))
print(ctl('plugin split 0 %s' % mode))
if plugin == 'J6':
    notes = (48, 55, 60, 64, 67, 70)
    print(ctl('plugin param 0 Arp %d' % (variant == 'arp1')))
    print(ctl('plugin param 0 Chorus 2'))	# the chorus on (both lines)
elif plugin == 'Bazz':
    notes = (36, 43)		# 43 slides over the held 36
    print(ctl('plugin param 0 Preset 1'))
elif plugin == 'MD':
    notes = (48, 55)		# legato (single trigger), the lowest key sounds
    print(ctl('plugin param 0 Program 24'))	# Shine On: delay into reverb
    print(ctl('plugin set 0 51 1'))		# Dly+Rev on
    print(ctl('plugin set 0 1 12'))		# Bend 12
elif plugin == 'SM':
    notes = (41, 60, 64, 67, 72)	# the bass section takes the lowest
    print(ctl('plugin param 0 Program 2'))	# Full Strings
    print(ctl('plugin set 0 20 1'))		# the phaser on
    print(ctl('plugin set 0 1 12'))		# Bend 12
elif plugin == 'MT':
    notes = (55, 60, 64, 69)
    print(ctl('plugin set 0 1 12'))		# Bend 12
elif plugin == 'OB':
    print(ctl('plugin param 0 Voices 16'))
    if variant == 'poly16':
        notes = (36, 43, 48, 52, 55, 58, 60, 62, 64, 67, 70, 72, 74, 76, 79, 84)
        # by index (names with spaces): LFO Pitch, LFO Cutof, LFO Rate, Resonance,
        # Cutoff, Env Amt, Vel Amp, A Release, Osc2 Mix, Uni Detune
        for index, value in ((44, 50), (46, 60), (42, 70), (21, 80), (20, 70), (23, 30),
                             (56, 64), (41, 40), (4, 90), (53, 60)):
            print(ctl('plugin set 0 %d %d' % (index, value)))
    else:
        notes = (57, 64)
        print(ctl('plugin set 0 0 1'))	# Keys 1: unison 8
else:			# Resonator
    notes = (48, 55, 60, 64)
    print(ctl('plugin bg 0 sync'))	# model swaps at a fixed block
    print(ctl('plugin param 0 Poly %d' % (0 if variant == 'poly1' else 2)))
    print(ctl('plugin param 0 Model %d' % (5 if variant == 'verb4' else 0)))
step(10)
for i, n in enumerate(notes):
    ctl('plugin note 0 %d %d' % (n, 110 - 3 * i if plugin == 'OB' else 110))
step(30)			# 0.3 s (the scheduler has sorted the split)
print(ctl('plugin 0'))
print(ctl('audiothreads'))
if plugin == 'Resonator' and variant == 'poly4':
    print(ctl('plugin param 0 Model 2'))	# String: prepared, swapped with a fade
    step(40)
    for n in (50, 57, 62, 65):
        ctl('plugin note 0 %d 90' % n)
    step(130)
elif plugin == 'OB':
    step(60)
    if variant == 'poly16':
        for n in notes[:4]:
            ctl('plugin note 0 %d 0' % n)
        step(20)
        for n in (61, 63, 65):		# into released voices, then stealing
            ctl('plugin note 0 %d 100' % n)
        notes = notes[4:] + (61, 63, 65)
        step(40)
        print(ctl('plugin param 0 Cutoff 40'))
    else:
        ctl('plugin note 0 69 100')	# a third key: steals 8 voices
        notes = notes + (69,)
        step(40)
        print(ctl('plugin param 0 Voices 32'))
        ctl('plugin note 0 72 100')
        notes = notes + (72,)
    step(50)
elif plugin in ('MD', 'SM', 'MT'):
    step(60)
    ctl('plugin bend 15 4096')	# half the range up (the slot's channel)
    step(60)
    ctl('plugin bend 15 0')
    if plugin == 'MT':
        ctl('plugin cc 15 3 64')	# the selector between A and B (B: no tape)
    step(50)
else:
    step(170)		# 2 s
for n in notes:
    ctl('plugin note 0 %d 0' % n)
if plugin == 'J6':
    print(ctl('plugin param 0 Arp 0'))
step(500 if plugin == 'J6' else 1000)	# 5 s of release (Resonator: 10 s, to its silence)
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
for variant in $VARIANTS; do
	run "$PLUGIN-off-$variant" off $variant 1 1
	for case in "$@"; do
		mode=${case%%:*}; rest=${case#*:}; threads=${rest%%:*}; overlap=${rest#*:}
		label="$PLUGIN-$mode-t$threads-o$overlap-$variant"
		run "$label" $mode $variant $threads $overlap
		status=$(grep '^slot=0 ' "$OUT/$label.log" | tail -2 | head -1)	# with the chord held
		stats=$(grep '^threads=' "$OUT/$label.log" | tail -1)
		joins=$(echo "$stats" | sed -n 's/.* joins_helper=\([0-9]*\).*/\1/p')
		splits=$(echo "$stats" | sed -n 's/.* split_blocks=\([0-9]*\).*/\1/p')	# blocks that ran split (split_tasks: only at the last sort)
		info="$(echo "$status" | sed 's/.* \(parts=[^ ]*\).*/\1/') split_blocks=$splits joins_helper=$joins"
		if ! echo "$status" | grep -q " split=$mode "; then
			echo "FAIL plugin_split: $label: the slot doesn't report split=$mode ($status)"
			failed=1
		elif ! grep '^slot=0 ' "$OUT/$label.log" | tail -1 | grep -q ' guard=0'; then
			echo "FAIL plugin_split: $label: a part wrote past its scratch ($(grep '^slot=0 ' "$OUT/$label.log" | tail -1))"
			failed=1
		elif [ $PLUGIN != J6 ] && ! grep '^slot=0 ' "$OUT/$label.log" | tail -1 | grep -q ' parts=0/'; then
			echo "FAIL plugin_split: $label: not silent at the end ($(grep '^slot=0 ' "$OUT/$label.log" | tail -1))"
			failed=1
		elif { [ $variant = arp0 ] || [ $variant = poly4 ] || [ $variant = verb4 ] || [ $variant = poly16 ] || [ $variant = uni8 ]; } \
			&& [ $threads -gt 1 ] && [ "$SPLIT$ITEM$GATE" = 000 ] \
			&& { [ "${splits:-0}" -lt 1 ] || [ "${joins:-0}" -lt 1 ]; }; then
			echo "FAIL plugin_split: $label: not split by the scheduler ($stats)"
			failed=1
		elif compare "$PLUGIN-off-$variant" "$label"; then
			echo "PASS plugin_split: $PLUGIN off = $mode, $threads threads, overlap $overlap, $variant ($info)"
		else
			echo "FAIL plugin_split: off != $label (logs: $OUT)"
			failed=1
		fi
	done
done
exit $failed
