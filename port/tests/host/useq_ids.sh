#!/bin/sh
# tools/useq_ids.py, the one-time converter of a card's useq.txt files to the
# instrument numbering of 2026-12-31 (INSTIDS 2), on a test SD directory
# (ids_sd.sh's performances, and a backup of performance 41): the dry run
# reports and writes nothing; the real run converts this tree's old file
# (41: 67 -> 200, 68 -> 201, the FX INS 69 -> 202, TAPEINS 68 -> 201) and its
# backup, keeps upstream's (40: 69, 70) and the one with INSTIDS (42), adds
# the line; a second run changes nothing (idempotent). No MDT needed.
#   tests/host/useq_ids.sh
set -e
HERE="$(dirname "$(readlink -f "$0")")"
PORT="$HERE/../.."
SD="$HERE/build/useq_ids"
rm -rf "$SD"
mkdir -p "$SD/PERFORMANCE/0"
sh "$HERE/ids_sd.sh" "$SD"
P="$SD/PERFORMANCE"
cp "$P/41/useq.txt" "$P/41/useq1.bak"
fail() { echo "FAIL useq_ids.sh: $*"; exit 1; }
sums() { find "$SD" -type f | sort | xargs md5sum; }

before=$(sums)
out=$(python3 "$PORT/tools/useq_ids.py" --dry-run "$SD")
[ "$(sums)" = "$before" ] || fail "the dry run wrote"
echo "$out" | grep -q "dry run: 2 converted, 1 upstream's, 1 already done, 0 errors" || fail "dry run: $out"

out=$(python3 "$PORT/tools/useq_ids.py" "$SD")
echo "$out" | grep -q "^2 converted, 1 upstream's, 1 already done, 0 errors" || fail "run: $out"
for f in "$P/41/useq.txt" "$P/41/useq1.bak"; do
	[ "$(sed -n 2p "$f")" = "INSTIDS 2" ] || fail "$f: no INSTIDS line"
	grep -qx "TRACK 2 0 0 201 1" "$f" || fail "$f: track 2 not 201"
	grep -qx "TRACK 3 0 0 200 1" "$f" || fail "$f: track 3 not 200"
	grep -qx "TRACK 0 0 0 1 1" "$f" || fail "$f: track 0 changed"
	grep -qx "TAPEINS 1 0 201 1 0" "$f" || fail "$f: TAPEINS not 201"
	grep -qx "F 0 0 26 202 255 0" "$f" || fail "$f: FX INS not 202"
done
[ "$(sed -n 2p "$P/40/useq.txt")" = "INSTIDS 2" ] || fail "40: no INSTIDS line"
grep -qx "TRACK 2 0 0 69 1" "$P/40/useq.txt" || fail "40: upstream's 69 changed"
grep -qx "TRACK 3 0 0 70 1" "$P/40/useq.txt" || fail "40: upstream's 70 changed"
[ "$(grep -c INSTIDS "$P/42/useq.txt")" = 1 ] || fail "42: INSTIDS twice"

before=$(sums)
out=$(python3 "$PORT/tools/useq_ids.py" "$SD")
[ "$(sums)" = "$before" ] || fail "the second run wrote"
echo "$out" | grep -q "^0 converted, 0 upstream's, 4 already done, 0 errors" || fail "second run: $out"
echo "PASS useq_ids.sh"
