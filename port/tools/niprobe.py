#!/usr/bin/env python3
"""Probe the HID interface of a Native Instruments controller on a Linux host
through /dev/hidrawN, no libraries needed. Devices: m32 = Komplete Kontrol M32
(stock firmware, default), jam = Maschine Jam; select with --dev jam.

  tools/niprobe.py [--dev D] desc         parse the HID report descriptor (report IDs, sizes)
  tools/niprobe.py [--dev D] watch        print changes of the input reports (named bits)
  tools/niprobe.py [--dev D] out HEX      send one output report (first byte = report ID)
  tools/niprobe.py [--dev D] feature ID   read a feature report
  tools/niprobe.py oled TEXT              draw TEXT on the M32 OLED (needs Pillow, e.g. port/.venv)

Findings (stock firmware): LEDs = output report 0x80, 21 brightness bytes in
panel order. OLED = output report 0xE0: header x, page, width, pages (4 x u16
little endian), then width * pages bytes, SSD1306 layout (one byte = 8 rows,
LSB at the top), bit set = dark pixel; 256 bytes per report, so 128 x 32 takes
two reports (pages 0-1 and 2-3). The OLED only takes host images while the
M32's MIDI port is being read (e.g. "amidi -p hw:N,0,0 -d"), otherwise the
firmware shows its own "MIDI Mode" screen.
  tools/niprobe.py [--dev D] ledscan ID LEN [VALUE]  light one byte of output report ID at a time

Access: run as root, or add a udev rule:
  KERNEL=="hidraw*", ATTRS{idVendor}=="17cc", MODE="0666"
"""
import fcntl, glob, os, struct, sys, time

VID = 0x17CC

# M32 report 1, bit n of bytes 1.. (from ni-usb/free-m32, hid-info)
M32_BUTTONS = ["shift", "scale", "arp", "undo", "quantize", "ideas", "loop", "metro",
           "tempo", "play", "rec", "stop", "preset_up", "preset_down", "left_m", "right_s",
           "browser", "plugin", "track", "octave_down", "octave_up", "unk15", "unk16", "unk17",
           "unk18", "touch1", "touch2", "touch3", "touch4", "touch5", "touch6", "touch7",
           "touch8", "joy_click", "unk22", "unk23", "unk24", "unk25", "unk26", "unk27"]

# Maschine Jam report 1, bit n of bytes 2.. (byte 1 = encoder), from
# ni-usb/cabl MaschineJam::Button
JAM_BUTTONS = (["song"] + ["scene%d" % i for i in range(1, 9)] +
               ["step", "padmode", "clear", "duplicate", "up", "left", "right", "down", "noterepeat"] +
               ["pad%d" % i for i in range(1, 65)] + ["group" + c for c in "ABCDEFGH"] +
               ["mst", "grp", "in", "cue", "browse", "macro", "level", "aux", "control", "auto",
                "perform", "variation", "lock", "tune", "swing", "shift", "play", "rec",
                "pageleft", "pageright", "tempo", "grid", "solo", "mute", "select",
                "enc_touch", "enc_push"])

DEVICES = {
    "m32": (0x1860, M32_BUTTONS, 1, 5),     # PID, names, first button byte, bytes
    "jam": (0x1500, JAM_BUTTONS, 2, 15),
}
DEV = "m32"


def find():
    PID = DEVICES[DEV][0]
    for dev in sorted(glob.glob("/sys/class/hidraw/hidraw*")):
        uevent = open(os.path.join(dev, "device", "uevent")).read()
        if "HID_ID=0003:%08X:%08X" % (VID, PID) in uevent:
            return "/dev/" + os.path.basename(dev), os.path.join(dev, "device", "report_descriptor")
    sys.exit("no %s found (is it plugged into this machine?)" % DEV)


def desc(path):
    """minimal HID report descriptor parser: report IDs with direction and bit size"""
    data = open(path, "rb").read()
    print("descriptor: %d bytes" % len(data))
    gl = {"size": 0, "count": 0, "id": 0, "page": 0}
    usages, sizes, depth, i = [], {}, 0, 0
    while i < len(data):
        b = data[i]
        n = (0, 1, 2, 4)[b & 3]
        val = int.from_bytes(data[i + 1:i + 1 + n], "little")
        tag, typ = b & 0xFC, (b >> 2) & 3
        i += 1 + n
        if tag == 0x04: gl["page"] = val
        elif tag == 0x74: gl["size"] = val
        elif tag == 0x94: gl["count"] = val
        elif tag == 0x84: gl["id"] = val
        elif typ == 2 and tag in (0x08, 0x18, 0x28):
            usages.append(val)
        elif tag in (0x80, 0x90, 0xB0):     # Input, Output, Feature
            kind = {0x80: "in", 0x90: "out", 0xB0: "feature"}[tag]
            bits = gl["size"] * gl["count"]
            key = (kind, gl["id"])
            sizes[key] = sizes.get(key, 0) + bits
            u = ",".join("%x" % x for x in usages[:4]) + ("..." if len(usages) > 4 else "")
            print("%s%-7s id %3d  %2d x %2d bit  page %04x usage %s%s" % (
                "  " * depth, kind, gl["id"], gl["count"], gl["size"], gl["page"], u,
                "  (const)" if val & 1 else ""))
            usages = []
        elif tag == 0xA0:
            depth += 1; usages = []
        elif tag == 0xC0:
            depth -= 1
    print("\nreport sizes (bytes, without ID):")
    for (kind, rid), bits in sorted(sizes.items()):
        print("  %-7s id %3d (0x%02x): %d" % (kind, rid, rid, (bits + 7) // 8))


def watch(dev):
    names, first, count = DEVICES[DEV][1:]
    fd = os.open(dev, os.O_RDWR)
    last = {}
    print("press buttons, turn knobs (ctrl-c to stop)")
    while True:
        r = os.read(fd, 1024)
        rid, body = r[0], r[1:]
        prev = last.get(rid)
        last[rid] = body
        if prev is None:
            print("report %d: %d bytes  %s" % (rid, len(body), body.hex(" ")))
            continue
        if prev == body:
            continue
        out = []
        for k in range(len(body)):
            if body[k] == prev[k]:
                continue
            n = k + 1 - first                   # button byte index
            if rid == 1 and 0 <= n < count:
                for bit in range(8):
                    m = 1 << bit
                    if (body[k] ^ prev[k]) & m:
                        b = n * 8 + bit
                        name = names[b] if b < len(names) else "bit%d" % b
                        out.append("%s %s" % (name, "down" if body[k] & m else "up"))
            else:
                out.append("[%d] %02x->%02x" % (k, prev[k], body[k]))
        print("%.3f r%d  %s" % (time.time() % 1000, rid, "  ".join(out)), flush=True)


def send(dev, data):
    fd = os.open(dev, os.O_RDWR)
    n = os.write(fd, data)
    print("sent %d bytes: %s" % (n, data.hex(" ")))


def feature(dev, rid, length=64):
    fd = os.open(dev, os.O_RDWR)
    buf = bytearray(length)
    buf[0] = rid
    HIDIOCGFEATURE = 0xC0004807 | (length << 16)    # _IOC(RW, 'H', 0x07, len)
    n = fcntl.ioctl(fd, HIDIOCGFEATURE, buf, True)
    print("feature 0x%02x: %d bytes  %s" % (rid, n, bytes(buf[:n]).hex(" ")))
    printable = bytes(buf[1:n]).replace(b"\0", b".")
    if any(32 <= c < 127 for c in printable):
        print("  text:", printable.decode("ascii", "replace"))


def oled(dev, text):
    from PIL import Image, ImageDraw, ImageFont
    im = Image.new("1", (128, 32), 0)
    d = ImageDraw.Draw(im)
    try:
        font = ImageFont.truetype("/usr/share/fonts/TTF/DejaVuSans-Bold.ttf", 14)
    except OSError:
        font = ImageFont.load_default()
    for n, line in enumerate(text.split("\\n")[:2]):
        d.text((2, n * 16), line, font=font, fill=1)
    px = im.load()
    fd = os.open(dev, os.O_RDWR)
    for page0 in (0, 2):
        data = bytearray()
        for page in (page0, page0 + 1):
            for x in range(128):
                b = 0
                for bit in range(8):
                    if not px[x, page * 8 + bit]:      # bit set = dark
                        b |= 1 << bit
                data.append(b)
        os.write(fd, bytes([0xE0]) + struct.pack("<4H", 0, page0, 128, 2) + bytes(data))


def ledscan(dev, rid, length, value=0x7F):
    fd = os.open(dev, os.O_RDWR)
    for k in range(length):
        buf = bytearray(length + 1)
        buf[0] = rid
        buf[1 + k] = value
        try:
            os.write(fd, bytes(buf))
        except OSError as e:
            sys.exit("write failed: %s" % e)
        input("byte %2d lit -- what lights up? (enter for next) " % k)
    os.write(fd, bytes([rid] + [0] * length))


def main():
    global DEV
    if len(sys.argv) > 2 and sys.argv[1] == "--dev":
        DEV = sys.argv[2]
        del sys.argv[1:3]
        if DEV not in DEVICES:
            sys.exit("unknown device %s (%s)" % (DEV, ", ".join(DEVICES)))
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    dev, rdesc = find()
    print("device", dev)
    cmd = sys.argv[1]
    if cmd == "desc":
        desc(rdesc)
    elif cmd == "watch":
        watch(dev)
    elif cmd == "out":
        send(dev, bytes.fromhex(sys.argv[2]))
    elif cmd == "feature":
        feature(dev, int(sys.argv[2], 0))
    elif cmd == "oled":
        oled(dev, " ".join(sys.argv[2:]))
    elif cmd == "ledscan":
        ledscan(dev, int(sys.argv[2], 0), int(sys.argv[3], 0),
                int(sys.argv[4], 0) if len(sys.argv) > 4 else 0x7F)
    else:
        sys.exit(__doc__)


if __name__ == "__main__":
    try:
        main()
    except KeyboardInterrupt:
        pass
