# pristine.sh - sourced by the host tests (run.sh, threads_identity.sh,
# plugin_split.sh) with HERE and PORT set: MDT (the binary, default
# host/build/mdt), RATE (its sample rate, from --help) and PRISTINE, a
# pristine SD card image with the content at that rate (tools/mksdimage.sh
# --rate), made when missing or older than the content.
MDT="${MDT:-$PORT/host/build/mdt}"
RATE=$("$MDT" --help 2>&1 | sed -n 's/.*(sample rate \([0-9]*\) Hz.*/\1/p')
[ -n "$RATE" ] || { echo "$MDT: no sample rate in --help" >&2; exit 1; }
IMAGES="$HERE/build"
PRISTINE="$IMAGES/pristine-$RATE.img"
mkdir -p "$IMAGES"
if [ ! -f "$PRISTINE" ] || [ -n "$(find "$PORT/../MicroDexed-touch/addon/SD" "$PORT/tools/sdcontent.py" -newer "$PRISTINE" | head -1)" ]; then
	"$PORT/tools/mksdimage.sh" --rate "$RATE" "$PRISTINE.$$" >/dev/null
	mv "$PRISTINE.$$" "$PRISTINE"
fi
