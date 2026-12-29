#!/usr/bin/env python3
"""Convert P6 PPM screenshots to PNG using Python stdlib zlib."""

import glob
import os
import struct
import zlib


def write_png(png_path, w, h, rgb_bytes):
    def chunk(tag, data):
        crc = zlib.crc32(tag + data) & 0xFFFFFFFF
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", crc)

    raw = bytearray()
    stride = w * 3
    for y in range(h):
        raw.append(0)
        raw.extend(rgb_bytes[y * stride:(y + 1) * stride])

    ihdr = struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)
    idat = zlib.compress(bytes(raw), 6)
    with open(png_path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n")
        f.write(chunk(b"IHDR", ihdr))
        f.write(chunk(b"IDAT", idat))
        f.write(chunk(b"IEND", b""))


def convert_dir(folder):
    for ppm in sorted(glob.glob(os.path.join(folder, "*.ppm"))):
        with open(ppm, "rb") as f:
            hdr = f.readline().decode("ascii").strip()
            assert hdr == "P6", f"Bad PPM header in {ppm}: {hdr}"
            dims = f.readline().decode("ascii").strip().split()
            w, h = int(dims[0]), int(dims[1])
            _maxv = f.readline()
            rgb = f.read(w * h * 3)
        png = os.path.splitext(ppm)[0] + ".png"
        write_png(png, w, h, rgb)
        os.remove(ppm)
        print(f"Converted -> {os.path.basename(png)} ({w}x{h})")


if __name__ == "__main__":
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    convert_dir(os.path.join(root, "sim", "screenshots"))
