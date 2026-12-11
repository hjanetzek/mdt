#!/bin/sh
#
# android-build.sh - build MicroDexed-touch for Android: libmdt.so per ABI
# (CMake with the NDK's toolchain file, android/CMakeLists.txt) and
# MDTActivity (android/java, javac and d8), packaged as
# android/build/mdt.apk (aapt2, zipalign for 16 KB pages): the libraries
# stripped (the unstripped ones stay in android/build/ABI/ for ndk-stack),
# resources from android/res and the generated icon (tools/android-icon.py),
# the version from MDT's firmware version and the commit count.
# The SD card content goes in as assets/sd.img (tools/android-sdimage.sh).
#
#   tools/android-build.sh [ABI ...]     default: arm64-v8a x86_64 (emulator)
#   tools/android-build.sh --install     also adb install -r (needs a device)
#   tools/android-build.sh --symbols     libraries with their symbols
#   MDT_SAMPLE_RATE=44100 tools/android-build.sh   another sample rate than
#                                        the ports' (sample-rate.mk: 48000)
#   MDT_BAZZ_DIR=<amyx-bazzline> tools/android-build.sh   with Bazz: PRIVATE
#                                        use only, never distribute the APK
#                                        (port/PLUGIN_PLAN_BAZZ.md)
#
# Signed with the debug key, or a release key from the environment:
#   MDT_KEYSTORE (file), MDT_KEY_ALIAS, MDT_KEYSTORE_PASS (and MDT_KEY_PASS,
#   default: the same)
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
# the libraries' and the SD card content's
RATE="${MDT_SAMPLE_RATE:-$(sed -n 's/^PORT_SAMPLE_RATE *= *//p' "$PORT/sample-rate.mk")}"

INSTALL=
SYMBOLS=
ABIS=
for ARG in "$@"; do
	case "$ARG" in
	--install) INSTALL=1 ;;
	--symbols) SYMBOLS=1 ;;
	*) ABIS="$ABIS $ARG" ;;
	esac
done
[ -n "$ABIS" ] || ABIS="arm64-v8a x86_64"

STRIP="$(ls "$NDK"/toolchains/llvm/prebuilt/*/bin/llvm-strip | head -1)"
rm -rf "$OUT/apk" && mkdir -p "$OUT/apk/lib"
for ABI in $ABIS; do
	echo "== $ABI"
	cmake -S "$PORT/android" -B "$OUT/$ABI" -G Ninja \
		-DCMAKE_TOOLCHAIN_FILE="$NDK/build/cmake/android.toolchain.cmake" \
		-DANDROID_ABI="$ABI" -DANDROID_PLATFORM="android-$MIN_SDK" \
		-DMDT_SAMPLE_RATE="$RATE" -DMDT_BAZZ_DIR="${MDT_BAZZ_DIR:-}" >/dev/null
	cmake --build "$OUT/$ABI"
	mkdir -p "$OUT/apk/lib/$ABI"
	if [ -n "$SYMBOLS" ]; then
		cp "$OUT/$ABI/libmdt.so" "$OUT/apk/lib/$ABI/"
	else
		"$STRIP" --strip-unneeded -o "$OUT/apk/lib/$ABI/libmdt.so" "$OUT/$ABI/libmdt.so"
	fi
done

# MDTActivity (Java): classes.dex
echo "== classes.dex"
rm -rf "$OUT/java" && mkdir -p "$OUT/java/classes"
javac -d "$OUT/java/classes" --release 11 -classpath "$PLATFORM/android.jar" \
	$(find "$PORT/android/java" -name '*.java')
"$TOOLS/d8" --release --min-api $MIN_SDK --lib "$PLATFORM/android.jar" --output "$OUT/apk" \
	$(find "$OUT/java/classes" -name '*.class')

# the SD card image, without its empty end (only when the content changed)
"$PORT/tools/android-sdimage.sh" "$OUT/assets/sd.img" "$RATE"

# resources: android/res and the icon
echo "== resources"
rm -rf "$OUT/res" && mkdir -p "$OUT/res"
cp -r "$PORT/android/res/." "$OUT/res/"
python3 "$PORT/tools/android-icon.py" "$OUT/res"
"$TOOLS/aapt2" compile --dir "$OUT/res" -o "$OUT/res.zip"

# the version: MDT's firmware version, the commit count of the port
# (and the commit: the app's info shows which build it is); a shallow clone
# has no commit count (CI checks out the whole history)
VERSION_CODE="$(git -C "$PORT" rev-list --count HEAD)"
VERSION_NAME="$(sed -n 's/^firmware_version *= *//p' "$PORT/../MicroDexed-touch/platformio.ini" | head -1)-android.$VERSION_CODE.$(git -C "$PORT" rev-parse --short=8 HEAD)"
[ "$(git -C "$PORT" rev-parse --is-shallow-repository)" = false ] ||
	echo "warning: a shallow clone: versionCode $VERSION_CODE is too low to update an installed app" >&2

# the manifest has no package (the Gradle build has it as namespace) and
# leaves extractNativeLibs to the build (libraries mapped from the APK)
sed 's|<manifest |<manifest package="org.mdtport.microdexedtouch" |; s|<application|<application android:extractNativeLibs="false"|' \
	"$PORT/android/AndroidManifest.xml" > "$OUT/AndroidManifest.xml"

echo "== mdt.apk ($VERSION_NAME, $VERSION_CODE)"
"$TOOLS/aapt2" link -o "$OUT/base.apk" --manifest "$OUT/AndroidManifest.xml" \
	-I "$PLATFORM/android.jar" --min-sdk-version $MIN_SDK -A "$OUT/assets" -R "$OUT/res.zip" \
	--target-sdk-version $TARGET_SDK --version-name "$VERSION_NAME" --version-code "$VERSION_CODE" \
	--replace-version --auto-add-overlay
# native libraries uncompressed, so they are mapped from the APK
(cd "$OUT/apk" && zip -q -r -0 "$OUT/base.apk" lib && zip -q "$OUT/base.apk" classes.dex)
"$TOOLS/zipalign" -f -P 16 4 "$OUT/base.apk" "$OUT/aligned.apk"
if [ -n "$MDT_KEYSTORE" ]; then
	"$TOOLS/apksigner" sign --ks "$MDT_KEYSTORE" --ks-key-alias "$MDT_KEY_ALIAS" \
		--ks-pass env:MDT_KEYSTORE_PASS --key-pass "env:${MDT_KEY_PASS:+MDT_KEY_PASS}${MDT_KEY_PASS:-MDT_KEYSTORE_PASS}" \
		--out "$OUT/mdt.apk" "$OUT/aligned.apk"
else
	"$TOOLS/apksigner" sign --ks "$HOME/.android/debug.keystore" --ks-pass pass:android \
		--key-pass pass:android --out "$OUT/mdt.apk" "$OUT/aligned.apk"
fi
rm -f "$OUT/base.apk" "$OUT/aligned.apk"
ls -l "$OUT/mdt.apk"

if [ -n "$INSTALL" ]; then
	"$SDK/platform-tools/adb" install -r "$OUT/mdt.apk"
fi
