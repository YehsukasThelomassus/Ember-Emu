#!/usr/bin/env python3
# SPDX-FileCopyrightText: Copyright 2026 Ember contributors
# SPDX-License-Identifier: GPL-3.0-or-later
"""Renders dist/ember.svg with a Chromium browser and writes dist/ember.ico, dist/ember.png
and the two pictures of the installer.

    make_icon.py <path of msedge.exe or chrome.exe>
"""
import pathlib
import struct
import subprocess
import sys
import tempfile
import zlib

DIST = pathlib.Path(__file__).resolve().parents[2] / "dist"
SIZES = (16, 20, 24, 32, 40, 48, 64, 128, 256)
SHEET = 512
# The installer's pictures, twice the size NSIS shows at 100 %, for high resolution screens.
PICTURES = {
    "installer-side.bmp": (328, 628, """
<div style="position:relative;width:328px;height:628px;overflow:hidden;background:
 radial-gradient(75% 42% at 60% 104%,rgba(255,90,31,.78),transparent),
 radial-gradient(120% 34% at 20% 108%,rgba(196,18,47,.7),transparent),#140f0d">
 <img src="ICON" width=212 height=212 style="position:absolute;left:58px;top:128px">
 <div style="position:absolute;width:328px;top:366px;text-align:center;font:600 54px Bahnschrift,'Segoe UI';color:#f8ebe2">Ember</div>
</div>"""),
    "installer-header.bmp": (300, 114, """
<div style="position:relative;width:300px;height:114px;background:#fff8f1">
 <img src="ICON" width=84 height=84 style="position:absolute;right:18px;top:15px">
</div>"""),
}


def read_png(data):
    """RGBA rows of an 8-bit RGBA PNG."""
    at, idat = 8, b""
    while at < len(data):
        size, kind = struct.unpack(">I4s", data[at:at + 8])
        body = data[at + 8:at + 8 + size]
        if kind == b"IHDR":
            width, height, depth, color = struct.unpack(">IIBB", body[:10])
            assert (depth, color) == (8, 6), "expected an RGBA screenshot"
        elif kind == b"IDAT":
            idat += body
        at += size + 12
    raw, stride, rows, prev = zlib.decompress(idat), width * 4, [], bytearray(width * 4)
    for y in range(height):
        kind, row = raw[y * (stride + 1)], bytearray(raw[y * (stride + 1) + 1:(y + 1) * (stride + 1)])
        for i in range(stride):
            a, b, c = (row[i - 4] if i > 3 else 0), prev[i], (prev[i - 4] if i > 3 else 0)
            p = a + b - c
            paeth = min((abs(p - a), 0, a), (abs(p - b), 1, b), (abs(p - c), 2, c))[2]
            row[i] = (row[i] + (0, a, b, (a + b) // 2, paeth)[kind]) & 255
        rows.append(row)
        prev = row
    return rows


def write_png(rows):
    def chunk(kind, body):
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body))
    size = len(rows)
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", size, size, 8, 6, 0, 0, 0)) +
            chunk(b"IDAT", zlib.compress(b"".join(b"\0" + bytes(r) for r in rows), 9)) + chunk(b"IEND", b""))


def write_bmp(rows):
    """An icon's 32-bit bitmap: bottom-up BGRA and an empty mask. Older tools read only this form."""
    size = len(rows)
    out = struct.pack("<IiiHHIIiiII", 40, size, size * 2, 1, 32, 0, 0, 0, 0, 0, 0)
    for row in reversed(rows):
        for x in range(size):
            r, g, b, a = row[x * 4:x * 4 + 4]
            out += bytes((b, g, r, a))
    return out + bytes(((size + 31) // 32 * 4) * size)


def screenshot(browser, name, body, folder):
    page, shot = folder / f"{name}.html", folder / f"{name}.png"
    page.write_text("<!doctype html><style>*{margin:0}img{display:block}</style>" +
                    body.replace("ICON", (DIST / "ember.svg").as_uri()), encoding="utf-8")
    subprocess.run([browser, "--headless=new", "--disable-gpu", "--hide-scrollbars", "--force-device-scale-factor=1",
                    "--allow-file-access-from-files", "--no-first-run", f"--user-data-dir={folder / 'profile'}",
                    "--default-background-color=00000000", f"--window-size={SHEET},{SHEET * 2}",
                    f"--screenshot={shot}", page.as_uri()], check=True, capture_output=True, timeout=60)
    return read_png(shot.read_bytes())


def render(browser, size, folder):
    rows = screenshot(browser, size, f'<img src="ICON" width={size} height={size}>', folder)
    return [row[:size * 4] for row in rows[:size]]


def picture(browser, name, folder):
    """A 24-bit Windows bitmap file, as NSIS reads it."""
    width, height, body = PICTURES[name]
    rows = screenshot(browser, name, body, folder)[:height]
    pixels = b""
    for row in reversed(rows):
        line = b"".join(bytes((row[i + 2], row[i + 1], row[i])) for i in range(0, width * 4, 4))
        pixels += line + bytes(-len(line) % 4)
    return (struct.pack("<2sIHHI", b"BM", 54 + len(pixels), 0, 0, 54) +
            struct.pack("<IiiHHIIiiII", 40, width, height, 1, 24, 0, len(pixels), 0, 0, 0, 0) + pixels)


def main():
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as tmp:
        images = {size: render(sys.argv[1], size, pathlib.Path(tmp)) for size in SIZES}
        for name in PICTURES:
            (DIST / name).write_bytes(picture(sys.argv[1], name, pathlib.Path(tmp)))
    blobs = [write_png(images[s]) if s >= 128 else write_bmp(images[s]) for s in SIZES]
    at, head = 6 + 16 * len(SIZES), struct.pack("<HHH", 0, 1, len(SIZES))
    for size, blob in zip(SIZES, blobs):
        head += struct.pack("<BBBBHHII", size & 255, size & 255, 0, 0, 1, 32, len(blob), at)
        at += len(blob)
    (DIST / "ember.ico").write_bytes(head + b"".join(blobs))
    (DIST / "ember.png").write_bytes(write_png(images[256]))


if __name__ == "__main__":
    main()
