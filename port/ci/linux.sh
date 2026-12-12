#!/bin/sh
# CI: the Linux desktop build (port/host), its regression tests and a
# tarball to run it from: OUTDIR/microdexed-touch-linux-ARCH.tar.gz with the
# program, the SD card content at the build's sample rate and run.sh (the
# Alpine package's launcher: the SD card directory in ~/.local/share).
#   port/ci/linux.sh [OUTDIR]     default: port/ci/out
# Needs CMake, Ninja, a C++17 compiler, SDL2, ALSA, JACK, zlib, Universal
# Ctags, Python 3; the resampler of sdcontent.py (sox, ffmpeg with soxr, or
# scipy) for the SD content. No Circle (circle-stdlib isn't needed).
set -e
PORT="$(cd "$(dirname "$(readlink -f "$0")")/.." && pwd)"
OUT="$(mkdir -p "${1:-$PORT/ci/out}" && cd "${1:-$PORT/ci/out}" && pwd)"
BUILD="$PORT/host/build-ci"
# never with Bazz (MDT_BAZZ_DIR: private builds only)
cmake -S "$PORT/host" -B "$BUILD" -G Ninja -DCMAKE_BUILD_TYPE=Release -DMDT_BAZZ_DIR=
cmake --build "$BUILD"
"$PORT/ci/no-bazz.sh" "$BUILD/mdt"

# the regression tests (a headless MDT on a UDP control port)
MDT="$BUILD/mdt" "$PORT/tests/host/run.sh"

NAME="microdexed-touch-linux-$(uname -m)"
STAGE="$BUILD/$NAME"
rm -rf "$STAGE"
mkdir -p "$STAGE"
cp "$BUILD/mdt" "$STAGE/mdt"
strip "$STAGE/mdt"
rate=$(sed -n 's/^MDT_SAMPLE_RATE:STRING=//p' "$BUILD/CMakeCache.txt")
python3 "$PORT/tools/sdcontent.py" --rate "$rate" "$STAGE/SD" | tail -1
echo "$rate" > "$STAGE/sample-rate"
cp "$PORT/packaging/alpine/microdexed-touch.sh" "$STAGE/microdexed-touch.sh"
cat > "$STAGE/run.sh" <<'RUN'
#!/bin/sh
# MicroDexed-touch from this directory: ./run.sh [mdt options] (./mdt --help);
# the SD card (a directory) goes to ~/.local/share/microdexed-touch/SD
here="$(dirname "$(readlink -f "$0")")"
MDT_SHARE="$here" MDT_BIN="$here/mdt" exec sh "$here/microdexed-touch.sh" "$@"
RUN
chmod +x "$STAGE/run.sh"
cat > "$STAGE/README.txt" <<TXT
MicroDexed-touch for the Linux desktop ($(uname -m)), a pre-release build of
https://github.com/hjanetzek/mdt ($(git -C "$PORT" rev-parse --short HEAD)).
Needs SDL2, ALSA, JACK (libjack; a server is optional), zlib.
Start: ./run.sh   (options: ./mdt --help; mouse = touch, arrows/Return = right
encoder, PageUp/PageDown/Escape = left encoder, F1-F4 = S1-S4)
TXT
tar -C "$BUILD" -czf "$OUT/$NAME.tar.gz" "$NAME"
echo "$OUT/$NAME.tar.gz"
