"""Reproduce the two controlled retail magazine checks on disposable BMX copies."""
import argparse
from pathlib import Path
import struct

# Mission, slot offset within inventory, observed pre-edit count, edited count, reserve
CASES = {
    b"SPBHD_02.bms": ("BH02", 1040, 27, 23, 270),
    b"TSBHD_01.bms": ("TS01", 1016, 20, 12, 280),
}


def decode(source):
    if not 1064 <= source.stat().st_size <= 64 * 1024**2:
        raise ValueError("Unexpected BMX file size")
    data = source.read_bytes()
    size, version, name = struct.unpack_from("<I4s12s", data)
    if (size, version) != (1064, b"701B") or name not in CASES:
        raise ValueError("Expected a BH02 or TS01 retail 1.4.0.20 save")
    code, offset, before, after, reserve = CASES[name]
    base, count, stride = struct.unpack_from("<III", data, 296)
    if count != 1 or stride != 1360 or base < size or base + stride > len(data):
        raise ValueError("Missing inventory record")
    if struct.unpack_from("<I", data, base + 1080)[0] != reserve:
        raise ValueError("Reserve ammo differs from the recorded loadout")
    tick, = struct.unpack_from("<I", data, 80)
    value, = struct.unpack_from("<I", data, base + offset)
    return code, tick, value, before, after, base + offset, data


def probe(source, output=None, restored=None):
    code, tick, value, before, after, pos, original = decode(source)
    if value != before:
        raise ValueError(f"Expected {before} rounds for the {code} probe")
    modified = bytearray(original)
    struct.pack_into("<I", modified, pos, after)
    if output:
        with output.open("xb") as stream:
            stream.write(modified)
        print(f"{code} wrote a test copy with {after} rounds")
    if restored:
        edited, saved = restored
        if edited.stat().st_size != len(original) or edited.read_bytes() != modified:
            raise ValueError("Test copy differs outside the expected magazine edit or has the wrong value")
        mission, now, rounds, *_ = decode(saved)
        if mission != code or now <= tick or rounds != after:
            raise ValueError("Mission, time or magazine did not match the reload probe")
        print(f"{code} at tick {tick} held {before} rounds, edited to {after}, saved again at {now} with {rounds}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    action = parser.add_mutually_exclusive_group(required=True)
    action.add_argument("--output", type=Path, help="new disposable test copy, never overwritten")
    action.add_argument("--check", nargs=2, type=Path, metavar=("EDITED", "RESAVED"))
    args = parser.parse_args()
    try:
        probe(args.source, args.output, args.check)
    except (ValueError, OSError, struct.error) as exc:
        parser.error(str(exc))
