"""Probe group life conditions and an order addressed to an absent group."""
import argparse
from pathlib import Path
import struct

from probe_humvee import mission, write_map


def events():
    mark = [0, 35, 0, 1, 1, -1, -1, 0]
    takeoff = [0, 3, 28, 16, 5, -1, -1, 0]
    rows = [mission.Event(actions=[mark])]
    for group in (16, 23, 24, 26, 58):
        for condition in (4, 5):
            for negate in (0, 1):
                test = [negate, 1, condition, group, -1, -1, -1, 0]
                rows.append(mission.Event(triggers=[test], actions=[mark]))
    rows.append(mission.Event(actions=[takeoff, [0, 5, 1, 77, 1, -1, -1, 0]]))
    rows.append(mission.Event(triggers=[[0, 3, 0, 21, -1, -1, -1, 0],
                                        [0, 4, 1, 77, 1, -1, -1, 0]], actions=[mark]))
    rows.append(mission.Event(flags=2, triggers=[[0, 1, 5, 16, -1, -1, -1, 0]], actions=[takeoff]))
    return rows


def inspect(path):
    data = path.read_bytes()
    if len(data) < 1064 or data[4:20].lower() != b"701bspbhd_00.bms":
        raise ValueError("Expected a Weapons Range South save")
    rows = events()
    base, count, size = struct.unpack_from("<III", data, 520)
    if (count, size) != (len(rows), 24) or base + count * size > len(data):
        raise ValueError("Unexpected event table")
    for table, field in ((536, "triggers"), (552, "actions")):
        records = [r for e in rows for r in getattr(e, field)]
        offset, n, stride = struct.unpack_from("<III", data, table)
        expected = b"".join(struct.pack("<8i", *r) for r in records)
        if (n, stride) != (len(records), 32) or data[offset:offset+n*stride] != expected:
            raise ValueError(f"Unexpected {field}")
    states = [data[base + i * size + 20] for i in range(count)]
    if states != [1] + [1, 0, 0, 1] * 5 + [1, 1, 0]:
        raise ValueError(f"Unexpected group results {states}")
    print(path.name, struct.unpack_from("<I", data, 80)[0], states)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path, help="Game directory or retail BMX save")
    parser.add_argument("--write", type=Path, help="New map directory")
    args = parser.parse_args()
    if args.write:
        doc = mission.load(args.source, "BH00").new("Empty groups")
        doc.save_limit = 3
        doc.events = events()
        write_map(args.source, args.write, doc)
    else:
        inspect(args.source)
