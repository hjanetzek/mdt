#!/bin/sh
#
# android-build.sh - build MicroDexed-touch for Android: libmdt.so per ABI
# (CMake with the NDK's toolchain file, android/CMakeLists.txt), packaged as
# android/build/mdt.apk (aapt2, zipalign for 16 KB pages, debug signature).
#
#   tools/android-build.sh [ABI ...]     default: arm64-v8a x86_64 (emulator)
#   tools/android-build.sh --install     also adb install -r (needs a device)
#
# SDK: ANDROID_HOME (default ~/Android/Sdk), the newest NDK and build tools in it.
#
set -e
PORT="$(cd "$(dirname "$0")/.." && pwd)"
SDK="${ANDROID_HOME:-$HOME/Android/Sdk}"
NDK="${ANDROID_NDK_HOME:-$(ls -d "$SDK"/ndk/* | sort -V | tail -1)}"
TOOLS="$(ls -d "$SDK"/build-tools/* | sort -V | tail -1)"
PLATFORM="$(ls -d "$SDK"/platforms/android-* | sort -V | tail -1)"
MIN_SDK=29
TARGET_SDK=35		# 36+: Back always finishes the activity (predictive back)
OUT="$PORT/android/build"

INSTALL=
ABIS=
for ARG in "$@"; do
	case "$ARG" in
	--install) INSTALL=1 ;;
	*) ABIS="$ABIS $ARG" ;;
	esac
done
[ -n "$ABIS" ] || ABIS="arm64-v8a x86_64"

mkdir -p "$OUT/apk/lib"
for ABI in $ABIS; do
	echo "== $ABI"
	cmake -S "$PORT/android" -B "$OUT/$ABI" -G Ninja \
		-DCMAKE_TOOLCHAIN_FILE="$NDK/build/cmake/android.toolchain.cmake" \
		-DANDROID_ABI="$ABI" -DANDROID_PLATFORM="android-$MIN_SDK" >/dev/null
	cmake --build "$OUT/$ABI"
	mkdir -p "$OUT/apk/lib/$ABI"
	cp "$OUT/$ABI/libmdt.so" "$OUT/apk/lib/$ABI/"
done

echo "== mdt.apk"
"$TOOLS/aapt2" link -o "$OUT/base.apk" --manifest "$PORT/android/AndroidManifest.xml" \
	-I "$PLATFORM/android.jar" --min-sdk-version $MIN_SDK \
	--target-sdk-version $TARGET_SDK
# native libraries uncompressed, so they are mapped from the APK
(cd "$OUT/apk" && zip -q -r -0 "$OUT/base.apk" lib)
"$TOOLS/zipalign" -f -P 16 4 "$OUT/base.apk" "$OUT/aligned.apk"
"$TOOLS/apksigner" sign --ks "$HOME/.android/debug.keystore" --ks-pass pass:android \
	--key-pass pass:android --out "$OUT/mdt.apk" "$OUT/aligned.apk"
rm -f "$OUT/base.apk" "$OUT/aligned.apk"
ls -l "$OUT/mdt.apk"

if [ -n "$INSTALL" ]; then
	"$SDK/platform-tools/adb" install -r "$OUT/mdt.apk"
fi
