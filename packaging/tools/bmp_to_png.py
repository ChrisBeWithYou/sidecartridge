#!/usr/bin/env python3
"""Convert the 32-bit BMP written by `sidecartridge --self-test --screenshot` to PNG.

Standard library only, so it runs anywhere Python 3 does. Used to make the
640x480 screenshot that PortMaster requires.

    python3 packaging/tools/bmp_to_png.py shot.bmp screenshot.png
"""

import struct
import sys
import zlib


def read_bmp(path):
    data = open(path, "rb").read()
    if data[:2] != b"BM":
        raise SystemExit(f"{path}: not a BMP file")
    offset = struct.unpack_from("<I", data, 10)[0]
    width, height = struct.unpack_from("<ii", data, 18)
    bpp = struct.unpack_from("<H", data, 28)[0]
    if bpp not in (24, 32):
        raise SystemExit(f"{path}: {bpp}-bit BMP not supported")
    bottom_up = height > 0
    height = abs(height)
    step = bpp // 8
    stride = (width * step + 3) & ~3
    rows = []
    for y in range(height):
        src_y = height - 1 - y if bottom_up else y
        start = offset + src_y * stride
        row = bytearray()
        for x in range(width):
            b, g, r = data[start + x * step: start + x * step + 3]
            row += bytes((r, g, b))
        rows.append(bytes(row))
    return width, height, rows


def write_png(path, width, height, rows):
    def chunk(kind, body):
        c = struct.pack(">I", len(body)) + kind + body
        return c + struct.pack(">I", zlib.crc32(kind + body) & 0xFFFFFFFF)

    raw = b"".join(b"\x00" + r for r in rows)
    png = b"\x89PNG\r\n\x1a\n"
    png += chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(raw, 9))
    png += chunk(b"IEND", b"")
    open(path, "wb").write(png)


def main():
    if len(sys.argv) != 3:
        raise SystemExit("usage: bmp_to_png.py in.bmp out.png")
    w, h, rows = read_bmp(sys.argv[1])
    write_png(sys.argv[2], w, h, rows)
    print(f"wrote {sys.argv[2]} ({w}x{h})")


if __name__ == "__main__":
    main()
