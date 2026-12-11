#!/bin/sh
# CI: the Android app (port/tools/android-build.sh: arm64-v8a for phones,
# x86_64 for the emulator) as OUTDIR/microdexed-touch-android.apk.
#   port/ci/android.sh [OUTDIR]     default: port/ci/out
# Needs the Android SDK with an NDK, build tools and a platform (ANDROID_HOME),
# a JDK, CMake, Ninja, Universal Ctags, Python 3, dosfstools, mtools and a
# resampler for sdcontent.py. Signing: MDT_KEYSTORE (+ MDT_KEY_ALIAS,
# MDT_KEYSTORE_PASS) if set, else the debug key, made if there is none (then
# each build has another key: an installed app must be uninstalled first).
set -e
PORT="$(cd "$(dirname "$(readlink -f "$0")")/.." && pwd)"
OUT="$(mkdir -p "${1:-$PORT/ci/out}" && cd "${1:-$PORT/ci/out}" && pwd)"
if [ -z "$MDT_KEYSTORE" ] && [ ! -f "$HOME/.android/debug.keystore" ]; then
	mkdir -p "$HOME/.android"
	keytool -genkeypair -keystore "$HOME/.android/debug.keystore" -storepass android \
		-keypass android -alias androiddebugkey -dname "CN=Android Debug,O=Android,C=US" \
		-keyalg RSA -keysize 2048 -validity 10000 >/dev/null
fi
# never with Bazz (MDT_BAZZ_DIR: private builds only)
MDT_BAZZ_DIR= "$PORT/tools/android-build.sh" arm64-v8a x86_64
"$PORT/ci/no-bazz.sh" "$PORT/android/build/arm64-v8a/libmdt.so" "$PORT/android/build/x86_64/libmdt.so"
cp "$PORT/android/build/mdt.apk" "$OUT/microdexed-touch-android.apk"
echo "$OUT/microdexed-touch-android.apk"
