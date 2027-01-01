"""Generate or check the Weapons Range test for the group 18 mission manual."""
import argparse
from pathlib import Path
import struct

from probe_humvee import mission, write_map


OFFSETS = (2, 1.5, 1, .75, .5, .25, 0)


def events():
    mark = [0, 35, 0, 1, 1, -1, -1, 0]
    rows = [mission.Event(actions=[mark])]
    for finish in (False, True):
        for i in range(len(OFFSETS)):
            for negate in (0, 1):
                tests = [[0, 2, 10, 10000, 1, -1, -1, 0]] if finish else []
                tests.append([negate, 2, 11, 10000, 18 + i, -1, -1, 0])
                rows.append(mission.Event(triggers=tests, actions=[mark]))
    return rows


def build(root):
    doc = mission.load(root, "BH00").new("Group conditions")
    doc.save_limit = 4
    start, = doc.objects
    doc.objects[0] = start.edited(heading=0)
    manual, = [o for o in mission.load(root, "TS03").objects if o.type == 2181]
    for i, distance in enumerate(OFFSETS):
        raw = bytearray(manual.raw)
        struct.pack_into("<H", raw, 8, 925 + i)
        obj = mission.Object(manual.partition, bytes(raw))
        doc.objects.append(obj.edited(x=start.x + distance, y=start.y + 4 + i * 4,
                                      z=30.5, group=18 + i))
    doc.objects.sort(key=lambda o: o.partition)
    bounds = (start.x - 5, start.x + 5, start.y + 32, start.y + 46)
    doc.areas = [[1, *(round(v * 65536) for v in bounds), 0, 0, 0]]
    doc.events = events()
    return doc


def inspect(path, finish):
    data = path.read_bytes()
    if len(data) < 1064 or data[4:20].lower() != b"701bspbhd_00.bms":
        raise ValueError("Expected a Weapons Range South save")
    rows = events()
    base, count, stride = struct.unpack_from("<III", data, 520)
    if (count, stride) != (len(rows), 24) or base + count * stride > len(data):
        raise ValueError("Unexpected event table")
    for table, field in ((536, "triggers"), (552, "actions")):
        records = [r for e in rows for r in getattr(e, field)]
        # The live table substitutes the zero-based index of the sole area.
        if field == "triggers":
            for record in records:
                if record[2] == 10:
                    record[4] = 0
        offset, n, size = struct.unpack_from("<III", data, table)
        expected = b"".join(struct.pack("<8i", *r) for r in records)
        if (n, size) != (len(records), 32) or data[offset:offset+n*size] != expected:
            raise ValueError(f"Unexpected {field}")
    fired = {0, *range(2, 15, 2)}
    if finish:
        fired.update((7, 16, 18, 20, 21, 24, 26, 28))
    for i in range(count):
        if data[base + i * stride + 20] != int(i in fired):
            raise ValueError(f"Different result at event {i}")
    print(path.name, struct.unpack_from("<I", data, 80)[0], count, "flags matched")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path, help="Game directory or retail BMX save")
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--write", type=Path, help="New map directory")
    mode.add_argument("--finish", action="store_true", help="Check the save in the finish area")
    args = parser.parse_args()
    if args.write:
        write_map(args.source, args.write, build(args.source))
    else:
        inspect(args.source, args.finish)
