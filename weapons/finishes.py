"""Compile the tracked RGB surface atlas into four wrap-safe detail maps."""
from pathlib import Path
import struct
import zlib

SIDE = 1254
STRIDE = SIDE * 3


def atlas(path):
    """Accept only the non-interlaced, 8-bit RGB PNG used by this build."""
    with path.open("rb") as source:
        data = source.read(8 * 1024 * 1024 + 1)
    if len(data) > 8 * 1024 * 1024 or not data.startswith(b"\x89PNG\r\n\x1a\n"):
        raise ValueError("Invalid finish atlas")
    pos = 8
    compressed = bytearray()
    while True:
        if pos + 12 > len(data):
            raise ValueError("Truncated finish atlas")
        size, kind = struct.unpack_from(">I4s", data, pos)
        end = pos + 8 + size
        if end + 4 > len(data) or zlib.crc32(data[pos + 4:end]) != struct.unpack_from(">I", data, end)[0]:
            raise ValueError("Invalid PNG chunk")
        if pos == 8:
            if kind != b"IHDR" or data[16:end] != struct.pack(">IIBBBBB", SIDE, SIDE, 8, 2, 0, 0, 0):
                raise ValueError("Expected a 1254 by 1254 RGB atlas")
        elif kind == b"IDAT":
            compressed.extend(data[pos + 8:end])
        elif kind == b"IEND":
            if size or end + 4 != len(data):
                raise ValueError("Unexpected PNG trailer")
            break
        elif not kind[0] & 32:
            raise ValueError("Unsupported PNG chunk")
        pos = end + 4

    decoder = zlib.decompressobj()
    size = (STRIDE + 1) * SIDE
    raw = decoder.decompress(compressed, size + 1)
    if len(raw) != size or not decoder.eof or decoder.unused_data:
        raise ValueError("Invalid PNG scanlines")
    previous = bytearray(STRIDE + 3)
    pixels = []
    for pos in range(0, size, STRIDE + 1):
        mode = raw[pos]
        if mode > 4:
            raise ValueError("Invalid PNG filter")
        # Three zero bytes supply the missing pixel to the left of the row.
        row = bytearray(3) + raw[pos + 1:pos + 1 + STRIDE]
        for i in range(3, len(row)):
            a, b, c = row[i - 3], previous[i], previous[i - 3]
            if mode == 4:  # PNG Paeth predictor
                pa, pb, pc = abs(b - c), abs(a - c), abs(a + b - 2 * c)
                predictor = a if pa <= pb and pa <= pc else b if pb <= pc else c
            else:
                predictor = (0, a, b, (a + b) // 2)[mode]
            row[i] = (row[i] + predictor) & 255
        previous = row
        pixels.append(bytes((19595 * r + 38470 * g + 7471 * b + 32768) >> 16
                            for r, g, b in zip(row[3::3], row[4::3], row[5::3])))
    return pixels


def tile(rows):
    # Preserve the original 64-row bicubic seam weights and integer rounding.
    weights = [2, 5] + list(range(10, 251, 4)) + [253]
    for _ in range(2):
        for y, weight in enumerate(weights):
            rows[y] = bytes((a * weight + b * (255 - weight) + 127) // 255
                            for a, b in zip(rows[y], rows[512 + y]))
        rows = list(zip(*rows[:512]))
    pixels = b"".join(map(bytes, rows))
    offset = 128 - round(sum(pixels) / len(pixels))
    return pixels.translate(bytes(min(255, max(0, n + offset)) for n in range(256)))


if __name__ == "__main__":
    image = atlas(Path(__file__).with_suffix(".png"))
    Path("finishes.bin").write_bytes(b"".join(
        tile([row[x:x + 576] for row in image[y:y + 576]])
        for y in (25, 652) for x in (25, 652)))
