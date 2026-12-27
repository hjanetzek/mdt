#!/bin/sh
# Controller regression tests on the Linux host build: starts host/build/mdt
# headless (own control port, no ALSA), plays each test script with the
# controller simulator ("# simulator: NAME.py" in the script, default
# mykontrol_sim.py) and stops MDT again.
#   tests/host/run.sh [SCRIPT.sim ...]       default: all tests/host/*.sim
#   MDT=host/build-clang/mdt tests/host/run.sh   another binary
# A .sim file holds simulator commands (tools/mykontrol_sim.py), one per
# line, "#" comments; "expect" lines make it a test. "# sd: COMMAND" runs
# COMMAND (sh, SD set to the test's card directory, MDT_TREE to
# MicroDexed-touch/) on the fresh card before MDT starts (files a test
# needs, e.g. MT's test tape).
set -e
HERE="$(dirname "$(readlink -f "$0")")"
PORT="$HERE/../.."
CONTROL=${MDT_TEST_PORT:-5100}	# another port for a second checkout (worktree)
# every test starts with the pristine card (host/sd may hold settings
# saved while using the desktop build), its content at the binary's rate
. "$HERE/pristine.sh"
[ $# -gt 0 ] || set -- "$HERE"/*.sim

failed=0
for test in "$@"; do
	fresh_sd "$IMAGES/sd"
	sd_setup=$(sed -n 's/^# sd: *//p' "$test")
	if [ -n "$sd_setup" ]; then
		SD="$IMAGES/sd" MDT_TREE="$PORT/../MicroDexed-touch" sh -c "$sd_setup" > /dev/null
	fi
	"$MDT" --headless --no-alsa --port $CONTROL --sd "$IMAGES/sd" \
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
