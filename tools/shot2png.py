#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: MIT
"""shot2png.py <shot.raw> [out.png] [swap]

Makes a PNG of a picture that tpk_display_dump() wrote to the card: a text
line "width height", then the RGB565 pixels. "swap" is for pixels with their
bytes the other way round. Without out.png the PNG gets the name of the dump.
Needs only Python.
"""
import struct
import sys
import zlib


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    args = [a for a in sys.argv[1:] if a != "swap"]
    swap = "swap" in sys.argv[2:]
    source = args[0]
    target = args[1] if len(args) > 1 else source.rsplit(".", 1)[0] + ".png"

    data = open(source, "rb").read()
    head, _, pixels = data.partition(b"\n")
    try:
        w, h = map(int, head.split())
    except ValueError:
        sys.exit(f"{source}: no 'width height' line at the start")
    if len(pixels) < w * h * 2:
        sys.exit(f"{source}: {w}x{h} needs {w * h * 2} bytes of pixels, the file has {len(pixels)}")

    values = struct.unpack(f"{'>' if swap else '<'}{w * h}H", pixels[: w * h * 2])
    rows = bytearray()
    for y in range(h):
        rows.append(0)  # PNG filter: none
        for v in values[y * w : (y + 1) * w]:
            rows += bytes(((v >> 11) * 255 // 31, (v >> 5 & 63) * 255 // 63, (v & 31) * 255 // 31))

    def chunk(kind, body):
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body))

    with open(target, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n")
        f.write(chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)))
        f.write(chunk(b"IDAT", zlib.compress(bytes(rows), 9)))
        f.write(chunk(b"IEND", b""))
    print(f"{target}: {w}x{h}")


if __name__ == "__main__":
    main()
