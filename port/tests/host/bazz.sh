#!/bin/sh
# The tests of Bazz (PLUGIN_AMYX_BAZZ: amyx-bazzline's bazz_voice), only in a
# private build with it (port/PLUGIN_PLAN_BAZZ.md: non-commercial code, never
# distributed):
#   cmake -S host -B host/build-bazz -G Ninja -DMDT_BAZZ_DIR=~/bastel/github/amyx-bazzline
#   cmake --build host/build-bazz
#   MDT_TEST_PORT=5175 tests/host/bazz.sh
# private/plugins_bazz.sim, plugin_twins.sh and plugin_split.sh with Bazz.
# Without such a build: SKIP (exit 0).
HERE="$(dirname "$(readlink -f "$0")")"
PORT="$HERE/../.."
export MDT="${MDT:-$PORT/host/build-bazz/mdt}"
if [ ! -x "$MDT" ] || ! grep -q '^MDT_BAZZ_DIR:PATH=.' "$(dirname "$MDT")/CMakeCache.txt" 2>/dev/null; then
	echo "SKIP bazz.sh: no build with Bazz ($MDT, MDT_BAZZ_DIR)"
	exit 0
fi
failed=0
"$HERE/run.sh" "$HERE/private/plugins_bazz.sim" || failed=1
MDT_TWIN_PLUGIN=Bazz "$HERE/plugin_twins.sh" || failed=1
MDT_SPLIT_PLUGIN=Bazz "$HERE/plugin_split.sh" "$@" || failed=1
exit $failed
