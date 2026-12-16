#!/bin/sh
# MicroDexed-touch (Linux build). Its SD card is a directory in the user's
# data directory (~/.local/share/microdexed-touch/SD), a copy of the
# package's SD card content (/usr/share/microdexed-touch/SD) made on the
# first start (with an older version's card, sd.img, copied over it: mtools).
# The samples on it are at the package's sample rate (MDT plays
# any WAV file at its rate: off pitch at another): a card of a package at
# another rate gets the package's sample files once (SD.rate: the card's
# rate). Audio through JACK when a server runs (MDT's own client
# "microdexed-touch", connected to the playback ports), else SDL; options:
# --audio-driver jack|sdl|none, --jack-connect none (see mdt --help).
# MDT_SHARE, MDT_BIN: another installation (the CI's tarball: its run.sh)
share="${MDT_SHARE:-/usr/share/microdexed-touch}"
# the binary: /usr/libexec (Alpine) or /usr/lib (Arch's layout)
bin="${MDT_BIN:-}"
for b in /usr/libexec/microdexed-touch/mdt /usr/lib/microdexed-touch/mdt; do
	[ -n "$bin" ] || { [ -x "$b" ] && bin="$b"; }
done
bin="${bin:-/usr/libexec/microdexed-touch/mdt}"
data="${XDG_DATA_HOME:-$HOME/.local/share}/microdexed-touch"
card="$data/SD"
rate="$(cat "$share/sample-rate" 2>/dev/null)"
if [ ! -d "$card" ]; then
	mkdir -p "$data"
	rm -rf "$card.new"
	cp -r "$share/SD" "$card.new"
	chmod -R u+w "$card.new"
	[ -z "$rate" ] || echo "$rate" > "$card.rate"
	# an older version's card (a FAT image): its files replace the defaults,
	# once; the image stays (it can be deleted afterwards)
	image="$data/sd.img"
	if [ -f "$image" ]; then
		if mcopy -s -o -n -m -i "$image" '::*' "$card.new/" 2>/dev/null; then
			chmod -R u+w "$card.new"
			r="$(cat "$image.rate" 2>/dev/null)"
			echo "${r:-44100}" > "$card.rate"	# its samples' rate (the refresh below)
			echo "microdexed-touch: $image copied to $card (the SD card is a directory now; the image isn't used any more)" >&2
		else
			echo "microdexed-touch: $image (an older version's card) couldn't be copied to $card (mtools' mcopy); $card has the default content" >&2
		fi
	fi
	mv "$card.new" "$card"
fi
if [ -n "$rate" ] && [ "$(cat "$card.rate" 2>/dev/null)" != "$rate" ]; then
	echo "microdexed-touch: the samples on $card at $rate Hz (the package's samples replace the card's)" >&2
	(cd "$share/SD" && find . -iname '*.wav') | while IFS= read -r f; do
		mkdir -p "$card/${f%/*}"
		cp -f "$share/SD/$f" "$card/$f"
		chmod u+w "$card/$f"
	done
	echo "$rate" > "$card.rate"
fi
exec "$bin" --sd "$card" "$@"
