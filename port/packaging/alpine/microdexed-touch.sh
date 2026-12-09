#!/bin/sh
# MicroDexed-touch (Linux build). Its SD card is an image in the user's data
# directory, made on the first start from the package's SD card content
# (/usr/share/microdexed-touch/SD); MDT rejects cards below 1 GB: a 2 GB
# sparse file. The samples on it are at the package's sample rate (MDT plays
# any WAV file at its rate: off pitch at another): an image of a package at
# another rate (before 48 kHz: 44.1) gets the package's sample files once
# (sd.img.rate: the image's rate). Audio through JACK when a server runs
# (MDT's own client "microdexed-touch", connected to the playback ports),
# else SDL; options: --audio-driver jack|sdl|none, --jack-connect none (see
# mdt --help).
# MDT_SHARE, MDT_BIN: another installation (the CI's tarball: its run.sh)
share="${MDT_SHARE:-/usr/share/microdexed-touch}"
# the binary: /usr/libexec (Alpine) or /usr/lib (Arch's layout)
bin="${MDT_BIN:-}"
for b in /usr/libexec/microdexed-touch/mdt /usr/lib/microdexed-touch/mdt; do
	[ -n "$bin" ] || { [ -x "$b" ] && bin="$b"; }
done
bin="${bin:-/usr/libexec/microdexed-touch/mdt}"
data="${XDG_DATA_HOME:-$HOME/.local/share}/microdexed-touch"
image="$data/sd.img"
rate="$(cat "$share/sample-rate" 2>/dev/null)"
if [ ! -f "$image" ]; then
	mkdir -p "$data"
	rm -f "$image.new"
	truncate -s 2048M "$image.new"
	mkfs.fat -F 32 -n MDT "$image.new" >/dev/null
	mcopy -s -i "$image.new" "$share"/SD/* ::/
	mv "$image.new" "$image"
	[ -z "$rate" ] || echo "$rate" > "$image.rate"
elif [ -n "$rate" ] && [ "$(cat "$image.rate" 2>/dev/null || echo 44100)" != "$rate" ]; then
	echo "microdexed-touch: the samples on $image at $rate Hz (the package's samples replace the card's)" >&2
	(cd "$share/SD" && find . -iname '*.wav' | sed 's|^\./||') | while IFS= read -r f; do
		dir="${f%/*}"
		[ "$dir" = "$f" ] || mmd -D s -i "$image" "::/$dir" 2>/dev/null || true
		mcopy -o -i "$image" "$share/SD/$f" "::/$f"
	done
	echo "$rate" > "$image.rate"
fi
exec "$bin" --sd "$image" "$@"
