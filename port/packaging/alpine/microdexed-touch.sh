#!/bin/sh
# MicroDexed-touch (Linux build). Its SD card is an image in the user's data
# directory, made on the first start from the package's SD card content
# (/usr/share/microdexed-touch/SD); MDT rejects cards below 1 GB: a 2 GB
# sparse file. Audio through JACK unless SDL_AUDIODRIVER says otherwise.
data="${XDG_DATA_HOME:-$HOME/.local/share}/microdexed-touch"
image="$data/sd.img"
if [ ! -f "$image" ]; then
	mkdir -p "$data"
	rm -f "$image.new"
	truncate -s 2048M "$image.new"
	mkfs.fat -F 32 -n MDT "$image.new" >/dev/null
	mcopy -s -i "$image.new" /usr/share/microdexed-touch/SD/* ::/
	mv "$image.new" "$image"
fi
export SDL_AUDIODRIVER="${SDL_AUDIODRIVER:-jack}"
exec /usr/libexec/microdexed-touch/mdt --sd "$image" "$@"
