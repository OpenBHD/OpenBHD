"""Generate the disposable BH00 startup test or check a matching pair of F5 saves."""
import argparse
from pathlib import Path
import struct

from bms import layout
from pff import files
from probe_event_flags import build


def startup(data):
    result = build(data)
    base, count = layout(result, True)
    table = base - 21 * 24
    for i in (5, 7, 11, 14, 15):
        struct.pack_into("<I", result, table + i * 24, 2)
    # Event 9 changes variable 88 ten seconds after startup.
    struct.pack_into("<I", result, table + 9 * 24 + 16, 10 * 4194304)
    struct.pack_into("<8i", result, base + (count + 29) * 32, 0, 5, 1, 88, 1, -1, -1, 0)
    for i in (5, 6, 7, 8, 11, 12):
        offset = table + i * 24
        first, = struct.unpack_from("<I", result, offset + 4)
        test = ((0, 3, 0, 9, -1, -1, -1, 0) if i > 8 else
                (0, 4, 1, 88, int(i <= 6), -1, -1, 0))
        for j in range(result[offset + 21]):
            struct.pack_into("<8i", result, base + 32 * (first + j), *test)
    result[555] = 3
    return result


def check(path, late):
    data = path.read_bytes()
    base, count, stride = struct.unpack_from("<III", data, 520)
    ticks, = struct.unpack_from("<I", data, 80)
    if data[4:20].lower() != b"701bspbhd_00.bms" or (count, stride) != (21, 24):
        raise ValueError("Expected a retail Weapons Range South save")
    if base + count * stride > len(data) or (ticks < 700 if late else ticks >= 620):
        raise ValueError("Check the event table and save times")
    indices = (5, 6, 7, 8, 11, 12)
    flags = [struct.unpack_from("<I", data, base + i * stride)[0] for i in indices]
    states = [data[base + i * stride + 20] for i in indices]
    if flags != [2, 0, 2, 0, 2, 0] or states != [0, int(late), 1, 1, 0, int(late)]:
        raise ValueError(f"Unexpected event flags {flags} or latches {states}")
    print(path.name, ticks, states)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path, help="Game directory or early BMX save")
    parser.add_argument("destination", type=Path, help="New output directory or late BMX save")
    args = parser.parse_args()
    if args.source.is_dir():
        archive = args.source / "localres.pff"
        args.destination.mkdir()
        with archive.open("rb") as stream:
            for name, offset, size in files(archive):
                if name.startswith("spbhd_00."):
                    stream.seek(offset)
                    data = stream.read(size)
                    (args.destination / name).write_bytes(startup(data) if name.endswith(".bms") else data)
    else:
        check(args.source, False)
        check(args.destination, True)
