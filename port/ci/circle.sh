#!/bin/sh
# CI: the Circle kernel for the Raspberry Pi 4 with Zynthian V4 hardware and a
# zip of a bootable SD card's files: OUTDIR/microdexed-touch-rpi4-zynthian-v4.zip
# (Circle's boot files, the kernel, config.txt, cmdline.txt and MDT's SD
# content at the port's sample rate; unzip to a FAT32 card of 1 GB or more).
#   port/ci/circle.sh [OUTDIR]     default: port/ci/out
# Needs the aarch64-none-elf toolchain on PATH (Arm GNU Toolchain), Universal
# Ctags, Python 3, wget (Circle's boot files), zip, a resampler for
# sdcontent.py. circle-stdlib is configured and built if it isn't yet.
set -e
PORT="$(cd "$(dirname "$(readlink -f "$0")")/.." && pwd)"
TOP="$PORT/.."
OUT="$(mkdir -p "${1:-$PORT/ci/out}" && cd "${1:-$PORT/ci/out}" && pwd)"
J="-j$(nproc)"
STDLIB="$TOP/circle-stdlib"
CIRCLE="$STDLIB/libs/circle"

if [ ! -f "$STDLIB/Config.mk" ]; then
	(cd "$STDLIB" && ./configure -r 4 -p aarch64-none-elf- -o ARM_ALLOW_MULTI_CORE \
		-o SAVE_VFP_REGS_ON_IRQ --kernel-max-size 32)
fi
make -C "$STDLIB" $J
make -C "$CIRCLE/lib/usb" $J
make -C "$CIRCLE/addon/tftpfileserver" $J
make -C "$CIRCLE/boot" firmware armstub64
for a in arduino teensyaudio synthdexed; do
	make -C "$PORT/addon/$a" $J
done
make -C "$PORT/app/mdt" $J MDT_BAZZ_DIR=	# never with Bazz (private builds only)
"$PORT/ci/no-bazz.sh" "$PORT/app/mdt/kernel8-rpi4.img"

NAME=microdexed-touch-rpi4-zynthian-v4
STAGE="$PORT/ci/build/$NAME"
rm -rf "$STAGE"
mkdir -p "$STAGE"
for f in start4.elf fixup4.dat bcm2711-rpi-4-b.dtb armstub8-rpi4.bin LICENCE.broadcom; do
	[ -f "$CIRCLE/boot/$f" ] && cp "$CIRCLE/boot/$f" "$STAGE/"
done
cp "$PORT/app/mdt/kernel8-rpi4.img" "$STAGE/"
cat > "$STAGE/config.txt" <<'CFG'
arm_64bit=1
kernel_address=0x80000
initial_turbo=0
armstub=armstub8-rpi4.bin
kernel=kernel8-rpi4.img
max_framebuffers=2
enable_uart=1
hdmi_force_hotplug=1
CFG
echo "sdcard=1" > "$STAGE/cmdline.txt"
rate=$(sed -n 's/^PORT_SAMPLE_RATE *= *//p' "$PORT/sample-rate.mk")
python3 "$PORT/tools/sdcontent.py" --rate "$rate" "$STAGE/sd" | tail -1
# MDT's SD content goes to the card's root, next to the boot files
(cd "$STAGE/sd" && tar cf - .) | (cd "$STAGE" && tar xf -)
rm -rf "$STAGE/sd"
cat > "$STAGE/README-microdexed-touch.txt" <<TXT
MicroDexed-touch for the Raspberry Pi 4 with Zynthian V4 hardware (Circle,
bare metal), a pre-release build of https://github.com/hjanetzek/mdt
($(git -C "$TOP" rev-parse --short HEAD)). Copy all files to a FAT32 SD card
(1 GB or more) and boot. Add loghost=A.B.C.D to cmdline.txt for the log
(port/tools/syslog.py).
TXT
rm -f "$OUT/$NAME.zip"
(cd "$STAGE" && zip -qr "$OUT/$NAME.zip" .)
echo "$OUT/$NAME.zip"
