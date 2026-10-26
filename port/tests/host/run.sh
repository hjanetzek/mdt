#!/bin/sh
# Controller regression tests on the Linux host build: starts host/build/mdt
# headless (own control port, no ALSA), plays each test script with the
# controller simulator ("# simulator: NAME.py" in the script, default
# mykontrol_sim.py) and stops MDT again.
#   tests/host/run.sh [SCRIPT.sim ...]       default: all tests/host/*.sim
# A .sim file holds simulator commands (tools/mykontrol_sim.py), one per
# line, "#" comments; "expect" lines make it a test.
set -e
HERE="$(dirname "$(readlink -f "$0")")"
PORT="$HERE/../.."
CONTROL=5100
[ -f "$PORT/host/sd.img" ] || "$PORT/tools/mksdimage.sh" >/dev/null
[ $# -gt 0 ] || set -- "$HERE"/*.sim

failed=0
for test in "$@"; do
	"$PORT/host/build/mdt" --headless --no-alsa --port $CONTROL --sd "$PORT/host/sd.img" \
		> "${test%.sim}.log" 2>&1 &
	sleep 6					# boot, SD loading
	commands=$(grep -v '^\s*#' "$test" | grep -v '^\s*$' | tr '\n' ';')
	simulator=$(sed -n 's/^# simulator: *//p' "$test" | head -1)
	if python3 "$PORT/tools/${simulator:-mykontrol_sim.py}" --port $CONTROL --quiet -c "$commands"; then
		echo "PASS $(basename "$test")"
	else
		echo "FAIL $(basename "$test") (log: ${test%.sim}.log)"
		failed=1
	fi
	"$PORT/tools/mdtctl.py" --host 127.0.0.1 --port $CONTROL quit >/dev/null 2>&1 || true
	wait
done
exit $failed
