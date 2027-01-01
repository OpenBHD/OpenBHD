"""Headless native scene checks. Inputs are a private copy of the open document."""
import struct
import zlib


def png(frame):
    width, height = 960, 540
    if len(frame) != width * height * 4:
        raise ValueError("Incomplete native frame")

    def chunk(tag, data):
        body = tag + data
        return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body))

    # The native view returns little-endian BGRX. Encode RGB scanlines without filters.
    rgb = bytearray(width*3)
    pixels = bytearray()
    for i in range(0, len(frame), width*4):
        row = frame[i:i+width*4]
        for channel in range(3):
            rgb[channel::3] = row[2-channel::4]
        pixels.append(0)
        pixels.extend(rgb)
    return (b"\x89PNG\r\n\x1a\n" +
            chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0)) +
            chunk(b"IDAT", zlib.compress(pixels, 3)) + chunk(b"IEND", b""))
