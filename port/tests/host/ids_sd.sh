#!/bin/sh
# ids_sd.sh SD - the performances ids.sim loads (its "# sd:" line), copies
# of the card's performance 0 (old sequencer files, no useq.txt) with:
#   40: upstream's: vintage.json (MD on MIDI channel 5, program 3 Brass,
#       volume 80, sends 30 / 10 / 20, pan 5; SM on OFF but played by the
#       song; MT on OFF and not played) and a useq.txt without INSTIDS
#       using upstream's VSC codes 69 (Minimoog) and 70 (Solina): kept
#   41: this tree's before 2026-12-31: a useq.txt without INSTIDS with LXR
#       (67) and plugin slot 1 (68) tracks and an FX INS to slot 2 (69):
#       converted to 200, 201, 202 while loading; a song playing note C4 on
#       track 1 (DX1) at step 1 with that FX INS
#   42: a useq.txt with INSTIDS 2: 69 and 201 as they are
# A row's cells: one per track (24), 255 none.
set -e
SD=${1:-$SD}
P="$SD/PERFORMANCE"
row() {	# ROW line: row 0, track $1 plays chain 0
	printf 'ROW 0'
	t=0
	while [ $t -lt 24 ]; do
		[ $t -eq "$1" ] && printf ' 0' || printf ' 255'
		t=$((t + 1))
	done
	printf '\n'
}
for n in 40 41 42; do
	rm -rf "$P/$n"
	cp -a "$P/0" "$P/$n"
	rm -f "$P/$n/plugins.json" "$P/$n/lxrdrums.json" "$P/$n/useq.txt"
done
cat > "$P/40/vintage.json" <<'EOF'
{
  "juno6": { "program": 0, "midi": 17, "vol": 100, "rev": 20, "dly1": 0, "dly2": 0, "pan": 20, "voices": 0, "key": 0 },
  "minimoog": { "program": 3, "midi": 5, "vol": 80, "rev": 30, "dly1": 10, "dly2": 20, "pan": 5, "voices": 0, "key": 0 },
  "solina": { "program": 2, "midi": 17, "vol": 90, "rev": 0, "dly1": 0, "dly2": 0, "pan": 30, "voices": 12, "key": 0 },
  "mellotron": { "program": 9, "midi": 17, "vol": 100, "rev": 20, "dly1": 0, "dly2": 0, "pan": 20, "voices": 0, "key": 0 }
}
EOF
cat > "$P/40/useq.txt" <<'EOF'
USEQ 2
TRACK 2 0 0 69 1
TRACK 3 0 0 70 1
END
EOF
{
	echo 'USEQ 2'
	echo 'TRACK 0 0 0 1 1'
	echo 'TRACK 2 0 0 68 1'
	echo 'TRACK 3 0 0 67 1'
	echo 'TAPEINS 1 0 68 1 0'
	row 0
	echo 'CHAIN 0 1 5 0 15 0'
	echo 'PAT 5 16 1 100 0 0 0'
	echo 'N 0 0 60 100 48 0 0'
	echo 'F 0 0 26 69 255 0'
	echo 'END'
} > "$P/41/useq.txt"
cat > "$P/42/useq.txt" <<'EOF'
USEQ 2
INSTIDS 2
TRACK 2 0 0 69 1
TRACK 3 0 0 201 1
END
EOF
