#!/usr/bin/env python3
"""Packs the PNG pictures inside a macOS .icns file tighter, in place, without changing a pixel.

iconutil saves them with light compression, so the icon took up about a sixth of the Mac download. This
compresses each picture's pixel data again at zlib's highest level and keeps everything else as it was (the
other icon entries, each picture's chunks and row filters). scripts/make-icons.sh runs it after iconutil.

    python3 scripts/icon/pack-icns.py Resources/AppIcon.icns
"""
import struct
import sys
import zlib

PNG_SIGNATURE = b"\x89PNG\r\n\x1a\n"


def png_chunks(png):
    """(kind, data) for each chunk of a PNG file."""
    i = len(PNG_SIGNATURE)
    while i < len(png):
        size = struct.unpack(">I", png[i:i + 4])[0]
        yield png[i + 4:i + 8], png[i + 8:i + 8 + size]
        i += 12 + size


def png_chunk(kind, data):
    return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))


def pack_png(png):
    """The same PNG with its pixel data (all IDAT chunks, joined into one) compressed at level 9."""
    chunks = list(png_chunks(png))
    pixels = zlib.decompress(b"".join(data for kind, data in chunks if kind == b"IDAT"))
    out, wrote_pixels = [PNG_SIGNATURE], False
    for kind, data in chunks:
        if kind != b"IDAT":
            out.append(png_chunk(kind, data))
        elif not wrote_pixels:
            out.append(png_chunk(b"IDAT", zlib.compress(pixels, 9)))
            wrote_pixels = True
    packed = b"".join(out)
    return packed if len(packed) < len(png) else png


def pack_icns(icns):
    if icns[:4] != b"icns":
        sys.exit("pack-icns: not an .icns file")
    body, i = b"", 8
    while i < len(icns):
        kind, size = icns[i:i + 4], struct.unpack(">I", icns[i + 4:i + 8])[0]
        data = icns[i + 8:i + size]
        if data.startswith(PNG_SIGNATURE):
            data = pack_png(data)
        body += kind + struct.pack(">I", len(data) + 8) + data
        i += size
    return b"icns" + struct.pack(">I", len(body) + 8) + body


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit("usage: pack-icns.py <file.icns>")
    path = sys.argv[1]
    with open(path, "rb") as f:
        before = f.read()
    after = pack_icns(before)
    with open(path, "wb") as f:
        f.write(after)
    print(f"==> Packed {path}: {len(before):,} -> {len(after):,} bytes")
