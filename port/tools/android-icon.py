#!/usr/bin/env python3
"""The Android launcher icon of MicroDexed-touch: "MDT" in the port's native
pixel font (app/mdt/nativefont.cpp, text size 2) above a strip of piano keys,
on MDT's teal; PNGs per density (res/mipmap-*/ic_launcher.png).

  tools/android-icon.py RESDIR
"""
import os, re, struct, sys, zlib

PORT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
DENSITIES = {"mdpi": 48, "hdpi": 72, "xhdpi": 96, "xxhdpi": 144, "xxxhdpi": 192}
TEAL, WHITE, BLACK, DARK = (0, 96, 104), (240, 240, 240), (16, 16, 16), (0, 64, 70)


def font2():
    """NativeFont2 rows (18 x 22 cells, MSB = left) by character"""
    text = open(os.path.join(PORT, "app/mdt/nativefont.cpp")).read()
    body = text[text.index("NativeFont2Rows"):]
    body = body[body.index("{") + 1:]
    glyphs = re.findall(r"\{([^{}]*)\}", body)[:95]
    return {chr(32 + i): [int(v, 0) for v in g.split(",") if v.strip()] for i, g in enumerate(glyphs)}


def render(size, glyphs):
    """the icon on a 96 x 96 grid, scaled to size"""
    grid = [[None] * 96 for _ in range(96)]
    def rect(x, y, w, h, c):
        for yy in range(y, y + h):
            for xx in range(x, x + w):
                if 0 <= xx < 96 and 0 <= yy < 96:
                    grid[yy][xx] = c
    # rounded tile
    rect(4, 4, 88, 88, TEAL)
    for (x, y) in [(4, 4), (88, 4), (4, 88), (88, 88)]:
        rect(x, y, 4, 4, None)
    rect(6, 6, 2, 2, TEAL); rect(88, 6, 2, 2, TEAL); rect(6, 88, 2, 2, TEAL); rect(88, 88, 2, 2, TEAL)
    # "MDT", 18 x 22 cells at scale 1.5
    x0, y0, sc = 8, 16, 1.5
    for n, ch in enumerate("MDT"):
        rows = glyphs[ch]
        for r, bits in enumerate(rows):
            for c in range(18):
                if (bits >> (17 - c)) & 1:
                    rect(int(x0 + (n * 18 + c) * sc), int(y0 + r * sc), 2, 2, WHITE)
    # keys
    rect(12, 60, 72, 24, WHITE)
    for k in range(1, 8):
        rect(12 + k * 9, 60, 1, 24, DARK)
    for k in (0, 1, 3, 4, 5):
        rect(12 + k * 9 + 6, 60, 6, 14, BLACK)
    # scale
    out = []
    for y in range(size):
        row = []
        for x in range(size):
            c = grid[y * 96 // size][x * 96 // size]
            row.append((0, 0, 0, 0) if c is None else c + (255,))
        out.append(row)
    return out


def png(path, rows):
    raw = b"".join(b"\0" + bytes(v for px in row for v in px) for row in rows)
    def chunk(t, d):
        return struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d))
    h, w = len(rows), len(rows[0])
    data = (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b""))
    open(path, "wb").write(data)


def main():
    res = sys.argv[1]
    glyphs = font2()
    for density, size in DENSITIES.items():
        d = os.path.join(res, "mipmap-" + density)
        os.makedirs(d, exist_ok=True)
        png(os.path.join(d, "ic_launcher.png"), render(size, glyphs))


if __name__ == "__main__":
    main()
