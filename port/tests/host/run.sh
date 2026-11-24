#!/bin/sh
# Controller regression tests on the Linux host build: starts host/build/mdt
# headless (own control port, no ALSA), plays each test script with the
# controller simulator ("# simulator: NAME.py" in the script, default
# mykontrol_sim.py) and stops MDT again.
#   tests/host/run.sh [SCRIPT.sim ...]       default: all tests/host/*.sim
#   MDT=host/build-clang/mdt tests/host/run.sh   another binary
# A .sim file holds simulator commands (tools/mykontrol_sim.py), one per
# line, "#" comments; "expect" lines make it a test.
set -e
HERE="$(dirname "$(readlink -f "$0")")"
PORT="$HERE/../.."
CONTROL=${MDT_TEST_PORT:-5100}	# another port for a second checkout (worktree)
# every test starts with the pristine card (host/sd.img may hold settings
# saved while using the desktop build)
IMAGES="$HERE/build"
mkdir -p "$IMAGES"
if [ ! -f "$IMAGES/pristine.img" ] || [ -n "$(find "$PORT/../MicroDexed-touch/addon/SD" -newer "$IMAGES/pristine.img" | head -1)" ]; then
	"$PORT/tools/mksdimage.sh" "$IMAGES/pristine.img" >/dev/null
fi
[ $# -gt 0 ] || set -- "$HERE"/*.sim

failed=0
for test in "$@"; do
	cp --sparse=always "$IMAGES/pristine.img" "$IMAGES/sd.img"
	"${MDT:-$PORT/host/build/mdt}" --headless --no-alsa --port $CONTROL --sd "$IMAGES/sd.img" \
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
