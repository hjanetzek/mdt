#!/bin/sh
#
# teensy-build.sh - compile MicroDexed-touch for the Teensy 4.1 (PlatformIO),
# the check of MDT_FIRST_PLAN.md rule 6: every MDT change builds there too.
#
#   tools/teensy-build.sh [-f "-D FLAG ..."] [ENV ...]
#
#   ENV   PlatformIO environments of MicroDexed-touch/platformio.ini
#         (default: psram-capacitive progmem_capacitive)
#   -f    extra build flags for all environments, e.g. -f "-D MY_KONTROL"
#
# Prints the memory use of each environment. Output: MicroDexed-touch/.pio,
# the hex also in MicroDexed-touch/release (both ignored by git).
#
set -e

MDT="$(cd "$(dirname "$0")/../../MicroDexed-touch" && pwd)"
FLAGS=
if [ "$1" = "-f" ]; then
	FLAGS="$2"
	shift 2
fi
[ $# -gt 0 ] || set -- psram-capacitive progmem_capacitive

# MDT tracks its release firmware (release/*.hex), which the builds
# overwrite: restored afterwards
trap 'git -C "$MDT" checkout -q -- release 2>/dev/null || true' EXIT

FAILED=
for ENV in "$@"; do
	LOG="$MDT/.pio/teensy-build-$ENV.log"
	mkdir -p "$MDT/.pio"
	printf '%-28s ' "$ENV"
	if PLATFORMIO_BUILD_FLAGS="$FLAGS" pio run -d "$MDT" -e "$ENV" >"$LOG" 2>&1; then
		echo ok
		grep 'teensy_size:  ' "$LOG" | sed 's/teensy_size:/   /'
	else
		echo FAILED, see $LOG
		grep -m 10 'error' "$LOG" | sed 's/^/    /'
		FAILED=1
	fi
done

[ -z "$FAILED" ]
