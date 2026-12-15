#!/usr/bin/env python3
"""Generate the Tandem application icon in PNG, ICO, ICNS and SVG formats.

Uses only the Python standard library so it works on any build machine.
Run from the project root: python3 tandem-native/packaging/make-icons.py
"""

import math
import os
import struct
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parent / "icons"
ROOT.mkdir(parents=True, exist_ok=True)


def rounded_rect(x, y, x0, y0, x1, y1, r):
    if x < x0 or x > x1 or y < y0 or y > y1:
        return False
    cx = min(max(x, x0 + r), x1 - r)
    cy = min(max(y, y0 + r), y1 - r)
    return (x - cx) ** 2 + (y - cy) ** 2 <= r * r


def rgba_at(size, x, y):
    """Return RGBA for one supersampled pixel in a size x size canvas."""
    s = size / 512.0
    px, py = x / s, y / s

    if not rounded_rect(px, py, 20, 20, 492, 492, 86):
        return (0, 0, 0, 0)

    if not rounded_rect(px, py, 44, 44, 468, 468, 68):
        return (36, 42, 51, 255)

    # Inner panel.
    r, g, b, a = 11, 14, 18, 255

    # Three waveform bars, matching the mark in the top bar.
    bars = [(154, 176, 216), (228, 136, 276), (302, 156, 236)]
    for bx, by, bh in bars:
        if rounded_rect(px, py, bx, by, bx + 56, by + bh, 18):
            r, g, b = 104, 221, 197

    # Small accent dot under the middle bar.
    if (px - 256) ** 2 + (py - 410) ** 2 <= 15 ** 2:
        r, g, b = 127, 163, 255

    return (r, g, b, a)


def render(size, ss=2):
    big = size * ss
    out = bytearray(size * size * 4)
    for y in range(size):
        for x in range(size):
            tr = tg = tb = ta = 0
            for sy in range(ss):
                for sx in range(ss):
                    r, g, b, a = rgba_at(big, x * ss + sx, y * ss + sy)
                    tr += r * a
                    tg += g * a
                    tb += b * a
                    ta += a
            n = ss * ss
            if ta == 0:
                out[(y * size + x) * 4:(y * size + x) * 4 + 4] = b"\0\0\0\0"
            else:
                out[(y * size + x) * 4] = tr // ta
                out[(y * size + x) * 4 + 1] = tg // ta
                out[(y * size + x) * 4 + 2] = tb // ta
                out[(y * size + x) * 4 + 3] = ta // n
    return bytes(out)


def png_bytes(size, pixels):
    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data) & 0xffffffff)

    raw = bytearray()
    stride = size * 4
    for y in range(size):
        raw.append(0)
        raw.extend(pixels[y * stride:(y + 1) * stride])

    ihdr = struct.pack(">IIBBBBB", size, size, 8, 6, 0, 0, 0)
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr)
            + chunk(b"IDAT", zlib.compress(bytes(raw), 9)) + chunk(b"IEND", b""))


def main():
    pngs = {}
    for size in (512, 256, 128):
        pixels = render(size)
        data = png_bytes(size, pixels)
        pngs[size] = data

    (ROOT / "tandem-512.png").write_bytes(pngs[512])
    (ROOT / "tandem-256.png").write_bytes(pngs[256])
    (ROOT / "tandem-128.png").write_bytes(pngs[128])

    # Windows ICO with a PNG-compressed 256 px image.
    ico = struct.pack("<HHH", 0, 1, 1)
    ico += struct.pack("<BBBBHHII", 0, 0, 0, 0, 1, 32, len(pngs[256]), 6 + 16)
    ico += pngs[256]
    (ROOT / "tandem.ico").write_bytes(ico)

    # macOS ICNS with PNG chunks for 128, 256 and 512 px.
    body = b""
    for kind, size in ((b"ic07", 128), (b"ic08", 256), (b"ic09", 512)):
        payload = pngs[size]
        body += kind + struct.pack(">I", len(payload) + 8) + payload
    (ROOT / "tandem.icns").write_bytes(b"icns" + struct.pack(">I", len(body) + 8) + body)

    # Scalable SVG version for Linux desktop themes.
    svg = """<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 512 512" width="512" height="512">
  <rect x="20" y="20" width="472" height="472" rx="86" fill="#242a33"/>
  <rect x="44" y="44" width="424" height="424" rx="68" fill="#0b0e12"/>
  <rect x="154" y="176" width="56" height="216" rx="18" fill="#68ddc5"/>
  <rect x="228" y="136" width="56" height="276" rx="18" fill="#68ddc5"/>
  <rect x="302" y="156" width="56" height="236" rx="18" fill="#68ddc5"/>
  <circle cx="256" cy="410" r="15" fill="#7fa3ff"/>
</svg>
"""
    (ROOT / "tandem.svg").write_text(svg)
    print("wrote icons to", ROOT)


if __name__ == "__main__":
    main()
