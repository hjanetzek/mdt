# pristine.sh - sourced by the host tests (run.sh, threads_identity.sh,
# plugin_split.sh, ...) with HERE and PORT set: MDT (the binary, default
# host/build/mdt), RATE (its sample rate, from --help), PRISTINE, a pristine
# SD card directory with the content at that rate (tools/sdcontent.py
# --rate), made when missing or older than the content, and fresh_sd DIR:
# DIR as a fresh copy of it (mdt --sd DIR).
MDT="${MDT:-$PORT/host/build/mdt}"
RATE=$("$MDT" --help 2>&1 | sed -n 's/.*(sample rate \([0-9]*\) Hz.*/\1/p')
[ -n "$RATE" ] || { echo "$MDT: no sample rate in --help" >&2; exit 1; }
IMAGES="$HERE/build"
PRISTINE="$IMAGES/pristine-$RATE"
mkdir -p "$IMAGES"
if [ ! -d "$PRISTINE" ] || [ -n "$(find "$PORT/../MicroDexed-touch/addon/SD" "$PORT/tools/sdcontent.py" -newer "$PRISTINE" | head -1)" ]; then
	rm -rf "$PRISTINE.$$"
	python3 "$PORT/tools/sdcontent.py" --rate "$RATE" "$PRISTINE.$$" >/dev/null
	rm -rf "$PRISTINE"
	mv "$PRISTINE.$$" "$PRISTINE"
	touch "$PRISTINE"
fi
fresh_sd() {
	rm -rf "$1"
	cp -a "$PRISTINE" "$1"
}
