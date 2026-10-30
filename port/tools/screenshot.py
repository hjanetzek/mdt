#!/usr/bin/env python3
"""Fetch the MicroDexed-touch display image (the sketch's 320x240 view) from
the Pi and write it as PNG.

  port/tools/screenshot.py [out.png] [--host PI_HOST] [--port 5000]
"""
import argparse, socket, struct, sys, time, zlib
import devkit


def png(path, width, height, rgb565):
    raw = bytearray()
    for y in range(height):
        raw.append(0)
        for p in rgb565[y * width:(y + 1) * width]:
            r, g, b = (p >> 11) & 31, (p >> 5) & 63, p & 31
            raw += bytes(((r << 3) | (r >> 2), (g << 2) | (g >> 4), (b << 3) | (b >> 2)))

    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))

    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n")
        f.write(chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0)))
        f.write(chunk(b"IDAT", zlib.compress(bytes(raw), 9)))
        f.write(chunk(b"IEND", b""))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("out", nargs="?", default="screenshot.png")
    ap.add_argument("--host", default=devkit.pi_host())
    ap.add_argument("--port", type=int, default=5000, help="control port")
    a = ap.parse_args()

    data = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    data.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 4 << 20)
    data.bind(("0.0.0.0", 5002))
    data.settimeout(1.0)

    ctl = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    ctl.sendto(b"screenshot", (a.host, a.port))

    pixels, total, size, got = None, None, None, 0
    deadline = time.time() + 10
    while time.time() < deadline:
        try:
            pkt, _ = data.recvfrom(2048)
        except socket.timeout:
            if total is not None:
                break
            continue
        first, total, w, h = struct.unpack_from("<IIII", pkt)
        if pixels is None:
            pixels, size = [0] * total, (w, h)
        n = (len(pkt) - 16) // 2
        pixels[first:first + n] = struct.unpack_from("<%dH" % n, pkt, 16)
        got += n
        if got >= total:
            break
    if pixels is None:
        sys.exit("no screenshot data received")
    png(a.out, size[0], size[1], pixels)
    print("%s: %dx%d, %d of %d pixels" % (a.out, size[0], size[1], got, total))


if __name__ == "__main__":
    main()
