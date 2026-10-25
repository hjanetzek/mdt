#!/usr/bin/env python3
"""Probe the HID interface of a Native Instruments Komplete Kontrol M32 (stock
firmware) on a Linux host through /dev/hidrawN, no libraries needed.

  tools/m32probe.py desc            parse the HID report descriptor (report IDs, sizes)
  tools/m32probe.py watch           print changes of the input reports (named bits)
  tools/m32probe.py out HEX         send one output report (first byte = report ID)
  tools/m32probe.py ledscan ID LEN  light one byte of output report ID at a time

Access: run as root, or add a udev rule:
  KERNEL=="hidraw*", ATTRS{idVendor}=="17cc", MODE="0666"
"""
import glob, os, select, sys, time

VID, PID = 0x17CC, 0x1860

# report 1, bit n of bytes 1.. (from ni-usb/free-m32, hid-info)
BUTTONS = ["shift", "scale", "arp", "undo", "quantize", "ideas", "loop", "metro",
           "tempo", "play", "rec", "stop", "preset_up", "preset_down", "left_m", "right_s",
           "browser", "plugin", "track", "octave_down", "octave_up", "unk15", "unk16", "unk17",
           "unk18", "touch1", "touch2", "touch3", "touch4", "touch5", "touch6", "touch7",
           "touch8", "joy_click", "unk22", "unk23", "unk24", "unk25", "unk26", "unk27"]


def find():
    for dev in sorted(glob.glob("/sys/class/hidraw/hidraw*")):
        uevent = open(os.path.join(dev, "device", "uevent")).read()
        if "HID_ID=0003:%08X:%08X" % (VID, PID) in uevent:
            return "/dev/" + os.path.basename(dev), os.path.join(dev, "device", "report_descriptor")
    sys.exit("no M32 found (is it plugged into this machine?)")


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
            if rid == 1 and k < 5:
                for bit in range(8):
                    m = 1 << bit
                    if (body[k] ^ prev[k]) & m:
                        out.append("%s %s" % (BUTTONS[k * 8 + bit], "down" if body[k] & m else "up"))
            else:
                out.append("[%d] %02x->%02x" % (k, prev[k], body[k]))
        print("%.3f r%d  %s" % (time.time() % 1000, rid, "  ".join(out)), flush=True)


def send(dev, data):
    fd = os.open(dev, os.O_RDWR)
    n = os.write(fd, data)
    print("sent %d bytes: %s" % (n, data.hex(" ")))


def ledscan(dev, rid, length):
    fd = os.open(dev, os.O_RDWR)
    for k in range(length):
        buf = bytearray(length + 1)
        buf[0] = rid
        buf[1 + k] = 0x7F
        try:
            os.write(fd, bytes(buf))
        except OSError as e:
            sys.exit("write failed: %s" % e)
        input("byte %2d lit -- what lights up? (enter for next) " % k)
    os.write(fd, bytes([rid] + [0] * length))


def main():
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
    elif cmd == "ledscan":
        ledscan(dev, int(sys.argv[2], 0), int(sys.argv[3], 0))
    else:
        sys.exit(__doc__)


if __name__ == "__main__":
    try:
        main()
    except KeyboardInterrupt:
        pass
