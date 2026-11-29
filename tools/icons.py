"""Draws Play's icons for the Home Screen and the browser's tab into a folder: icon-180.png, icon-192.png and
icon-512.png. The mark is a green board with two light and two dark discs, the same as web/icon.svg, painted
with four samples a pixel each way so its edges are smooth. Run by tools/build.sh.
    python3 tools/icons.py build/web"""
import os
import struct
import sys
import zlib

BOARD, INNER, LIGHT, DARK = (0x1f, 0x5c, 0x46), (0x27, 0x72, 0x55), (0xf4, 0xef, 0xe4), (0x19, 0x1c, 0x20)


def inside_round(x, y, x0, y0, w, h, r):
    if x < x0 or y < y0 or x > x0 + w or y > y0 + h:
        return False
    cx = min(max(x, x0 + r), x0 + w - r)
    cy = min(max(y, y0 + r), y0 + h - r)
    return (x - cx) ** 2 + (y - cy) ** 2 <= r * r


def color_at(x, y):
    """The mark on a grid of 32, as icon.svg draws it; the full square for a Home Screen icon."""
    for cx, cy, c in ((11, 11, LIGHT), (21, 21, LIGHT), (21, 11, DARK), (11, 21, DARK)):
        if (x - cx) ** 2 + (y - cy) ** 2 <= 25:
            return c
    if inside_round(x, y, 3, 3, 26, 26, 4):
        return INNER
    return BOARD


def draw(n):
    out, k = bytearray(), 32.0 / n
    for py in range(n):
        for px in range(n):
            acc = [0, 0, 0]
            for sy in range(4):
                for sx in range(4):
                    c = color_at((px + (sx + 0.5) / 4) * k, (py + (sy + 0.5) / 4) * k)
                    for i in range(3):
                        acc[i] += c[i]
            out += bytes(int(v / 16 + 0.5) for v in acc) + b"\xff"
    return bytes(out)


def write(path, n, rgba):
    raw = b"".join(b"\0" + rgba[y * n * 4:(y + 1) * n * 4] for y in range(n))

    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data) & 0xffffffff)
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", n, n, 8, 6, 0, 0, 0)) +
                chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b""))


if __name__ == "__main__":
    folder = sys.argv[1]
    for n in (180, 192, 512):
        write(os.path.join(folder, "icon-%d.png" % n), n, draw(n))
