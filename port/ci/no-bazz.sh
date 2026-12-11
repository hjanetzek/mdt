#!/bin/sh
# no-bazz.sh FILE ...: fails if a build holds Bazz (PLUGIN_AMYX_BAZZ,
# amyx-bazzline's bazz_voice: non-commercial LXR02 Open-Source code, for
# private builds only, port/PLUGIN_PLAN_BAZZ.md). The marker is bazz_voice's
# licence id in its descriptor (kept in any binary that registers it).
MARK='LicenseRef-LXR02''-Open'
for f in "$@"; do
	[ -f "$f" ] || { echo "no-bazz.sh: no $f" >&2; exit 1; }
	if grep -q -a "$MARK" "$f"; then
		echo "no-bazz.sh: $f contains Bazz (non-commercial code): not for distribution" >&2
		exit 1
	fi
done
