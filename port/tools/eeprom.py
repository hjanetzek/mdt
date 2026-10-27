#!/usr/bin/env python3
"""Read or replace the configuration (bootconf.txt) in a Raspberry Pi 4
bootloader EEPROM image (pieeprom-*.bin), as rpi-eeprom-config does:
  eeprom.py IMAGE                          print the configuration
  eeprom.py IMAGE --config FILE --out OUT  OUT: IMAGE with FILE as configuration
The image is a chain of sections (magic, length, big endian, 8-byte
aligned); bootconf.txt is a file section (magic, length, 12-byte name,
4 bytes, data), followed by a padding section up to the next one."""
import argparse, struct, sys

MAGIC = 0x55aaf00f
MAGIC_MASK = 0xfffff00f
FILE_MAGIC = 0x55aaf11f
PAD_MAGIC = 0x55aafeef
FILE_HDR_LEN = 20                       # magic, length, name
FILENAME_LEN = 12
ERASE_ALIGN_SIZE = 4096                 # the last 4 KiB are the bootloader's
PARTITION_START = 64 * 1024             # modifiable files are after this


def sections(image):
    offset = 0
    while offset < len(image):
        magic, length = struct.unpack_from(">LL", image, offset)
        if magic in (0, 0xffffffff):
            break
        if magic & MAGIC_MASK != MAGIC:
            sys.exit("corrupt image: magic %08x at %d" % (magic, offset))
        name = ""
        if magic == FILE_MAGIC:
            name = image[offset + 8:offset + FILE_HDR_LEN].decode().rstrip("\0")
        yield magic, offset, length, name
        offset = (offset + 8 + length + 7) & ~7


def find_config(image):
    """offset and length of bootconf.txt, start of the next real section"""
    found = None
    for magic, offset, length, name in sections(image):
        if found is None:
            if magic == FILE_MAGIC and name == "bootconf.txt" and offset >= PARTITION_START:
                found = (offset, length)
        elif magic != PAD_MAGIC:
            return found + (offset, False)
    if found is None:
        sys.exit("no bootconf.txt in the image")
    return found + (len(image) - ERASE_ALIGN_SIZE, True)


def read_config(image):
    offset, length, _, _ = find_config(image)
    start = offset + 4 + FILE_HDR_LEN
    return bytes(image[start:start + length - FILENAME_LEN - 4])


def write_config(image, config):
    offset, _, next_offset, is_last = find_config(image)
    if offset + FILE_HDR_LEN + len(config) > min(next_offset, len(image) - ERASE_ALIGN_SIZE):
        sys.exit("configuration too large")
    struct.pack_into(">L", image, offset + 4, len(config) + FILENAME_LEN + 4)
    start = offset + 4 + FILE_HDR_LEN
    image[start:start + len(config)] = config
    pad = start + len(config)
    while pad % 8:
        image[pad] = 0xff
        pad += 1
    pad_bytes = next_offset - pad
    if pad_bytes >= 8 and not is_last:
        pad_bytes -= 8
        struct.pack_into(">LL", image, pad, PAD_MAGIC, pad_bytes)
        pad += 8
    image[pad:pad + pad_bytes] = b"\xff" * pad_bytes


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("image")
    ap.add_argument("--config", help="new bootconf.txt")
    ap.add_argument("--out", help="the new image")
    args = ap.parse_args()

    image = bytearray(open(args.image, "rb").read())
    if not args.config:
        sys.stdout.write(read_config(image).decode())
        return
    if not args.out:
        sys.exit("--config needs --out")
    config = open(args.config, "rb").read()
    write_config(image, config)
    if read_config(image) != config:
        sys.exit("verification failed")
    open(args.out, "wb").write(image)


if __name__ == "__main__":
    main()
