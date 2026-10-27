#!/bin/sh
# Set the Pi's boot order remotely, by a bootloader EEPROM update from the
# SD card: the boot ROM finds recovery.bin on the card, flashes pieeprom.upd
# (checked against pieeprom.sig), renames itself to RECOVERY.000 and
# reboots.
#   eeprom-update.sh sd     SD card first, then network (BOOT_ORDER=0xf21):
#                           standalone ("prod") boot without the netboot try
#   eeprom-update.sh net    network first, then SD card (0xf12): development
# Needs a running MDT kernel with sdupdate=1 (as tools/sd-install.sh). The
# image is the bootloader the Pi has (2022-03-10) with the configuration
# below (Zynthian's, DHCP_TIMEOUT shortened); downloads are pinned by
# checksum and kept in build/eeprom.
set -e
. "$(dirname "$(readlink -f "$0")")/devkit.sh"
devkit_need PI_HOST

case "$1" in
sd) ORDER=0xf21 ;;
net) ORDER=0xf12 ;;
*) echo "usage: $0 sd|net" >&2; exit 1 ;;
esac

RPI_EEPROM=https://raw.githubusercontent.com/raspberrypi/rpi-eeprom/5410f75078a3a8059dc4bb2c938e916858ab4771
DIR="$PORT/build/eeprom"
mkdir -p "$DIR"
fetch() {	# fetch PATH SHA256
	f="$DIR/$(basename "$1")"
	if ! echo "$2  $f" | sha256sum -c --status 2>/dev/null; then
		curl -sSf -o "$f" "$RPI_EEPROM/$1"
		echo "$2  $f" | sha256sum -c --status || { echo "checksum mismatch: $1" >&2; rm -f "$f"; exit 1; }
	fi
}
fetch firmware-2711/old/stable/pieeprom-2022-03-10.bin 922fd31b1510f6664961126a21985832f0c7df140bd4f00d4cca47e340c5d267
fetch firmware-2711/default/recovery.bin 86dad388a562e7706f424fca0b32eba61a69f4df46cc1681aa4100b13e337ef7

cat > "$DIR/bootconf.txt" <<EOF
[all]
BOOT_UART=0
WAKE_ON_GPIO=1
POWER_OFF_ON_HALT=0
DHCP_TIMEOUT=20000
DHCP_REQ_TIMEOUT=4000
TFTP_FILE_TIMEOUT=30000
ENABLE_SELF_UPDATE=1
DISABLE_HDMI=0
BOOT_ORDER=$ORDER
EOF
python3 "$PORT/tools/eeprom.py" "$DIR/pieeprom-2022-03-10.bin" --config "$DIR/bootconf.txt" --out "$DIR/pieeprom.upd"
{ sha256sum < "$DIR/pieeprom.upd" | cut -d' ' -f1; echo "ts: $(date -u +%s)"; } > "$DIR/pieeprom.sig"

for f in pieeprom.upd pieeprom.sig recovery.bin; do
	curl -sS --fail --max-time 60 -T "$DIR/$f" "tftp://$PI_HOST/$f.new"
done
for f in pieeprom.upd pieeprom.sig recovery.bin; do	# recovery.bin last
	reply=$("$PORT/tools/mdtctl.py" --host "$PI_HOST" sdmv "$f.new" "$f")
	[ "$reply" = ok ] || { echo "sdmv $f: $reply" >&2; exit 1; }
done
echo "EEPROM update (BOOT_ORDER=$ORDER) is on the SD card; it is flashed at the next boot"
echo "(tools/mdtctl.py reboot). Afterwards remove it: tools/mdtctl.py sdrm pieeprom.upd; ... sdrm pieeprom.sig"
