"""Generate Weapons Range order tests or verify the corresponding retail F5 save."""
import argparse
from pathlib import Path
import struct

from probe_humvee import mission, write_map

# MED action, subtype, recipient, destination or value, waypoint.
ORDERS = (
    (19, 0, 4207, 22, -1), (19, 0, 4207, 22, 0),
    (19, 0, 4207, 127, -1), (19, 0, 4207, 126, -1),
    (1, 0, 58, 22, 0), (1, 0, 58, 22, -1),
    (2, 0, 58, -1, -1), (20, 0, 4207, -1, -1), (22, 0, 4207, -1, -1),
    (21, 30, 4207, 30, -1), (21, 29, 4207, 30, -1),
)
# Isolate the orders from TS01 before its squad transfer. Keep the
# original 23-flag fixture reproducible for existing retail saves.
BLUE_ORDERS = (
    (3, 28, 1, 5, -1), (3, 28, 1, 1, -1), (3, 41, 1, 100, -1), (3, 42, 1, 10, 10),
)


def events(conditions, blue=False):
    marker = [[0, 35, 0, 1, 1, -1, -1, 0]]
    rows = [mission.Event(actions=marker)]
    if conditions:
        for kind, actor in ((2, 16), (2, 73), (2, 4207), (1, 58), (2, 10000), (2, 659)):
            for sub in (4, 5):
                for neg in (0, 1):
                    test = [neg, kind, sub, actor, -1, -1, -1, 0]
                    rows.append(mission.Event(triggers=[test], actions=marker))
        # Valiant Soldiers event 72, without the one-second delay.
        rows.append(mission.Event(triggers=[[0, 2, 4, i, -1, -1, -1, 0] for i in (16, 73)],
                                  actions=[[0, 20, 0, 2297, -1, -1, -1, 0]]))
        rows.append(mission.Event(triggers=[[0, 3, 0, 25, -1, -1, -1, 0]], actions=marker))
    else:
        for i, order in enumerate(ORDERS + (BLUE_ORDERS if blue else ()), 1):
            before = [0, 5, 1, i, 1, -1, -1, 0]
            after = [0, 5, 1, i, 2, -1, -1, 0]
            rows.append(mission.Event(actions=[before, [0, *order, -1, 0], after]))
            latch = [0, 3, 0, len(rows)-1, -1, -1, -1, 0]
            value = [0, 4, 1, i, 2, -1, -1, 0]
            rows.append(mission.Event(triggers=[latch, value], actions=marker))
    return rows


def build(root, conditions, blue=False):
    doc = mission.load(root, "BH00").new("Order recipients")
    doc.save_limit = 4
    wp, = [o for o in mission.load(root, "BH01").objects if o.id == 659]
    if (wp.type, wp.route, wp.waypoint) != (6005, 22, 0):
        raise ValueError("Expected the original BH01 marker")
    doc.objects.append(wp.edited(x=1255, y=165, z=31))
    doc.objects.sort(key=lambda o: o.partition)
    doc.events = events(conditions, blue)
    return doc


def inspect(path, conditions, blue=False):
    data = path.read_bytes()
    if len(data) < 1064 or data[4:20].lower() != b"701bspbhd_00.bms":
        raise ValueError("Expected a Weapons Range South save")
    rows = events(conditions, blue)
    start, count, stride = struct.unpack_from("<III", data, 520)
    if (count, stride) != (len(rows), 24) or start + count*stride > len(data):
        raise ValueError("Invalid event table")
    for table, field in ((536, "triggers"), (552, "actions")):
        records = [r for e in rows for r in getattr(e, field)]
        offset, n, size = struct.unpack_from("<III", data, table)
        expected = b"".join(struct.pack("<8i", *r) for r in records)
        if (n, size) != (len(records), 32) or data[offset:offset+n*size] != expected:
            raise ValueError(f"Unexpected {field}")
    fired = ({0, 1, 4, 5, 8, 9, 12, 13, 16, 18, 19, 21, 24, 25, 26}
             if conditions else set(range(count)))
    for i in range(count):
        if data[start+i*stride+20] != int(i in fired):
            raise ValueError(f"Unexpected flag at event {i}")
    print(path.name, "tick", struct.unpack_from("<I", data, 80)[0], count, "flags matched")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path, help="Game directory or original F5 save")
    variant = parser.add_mutually_exclusive_group()
    variant.add_argument("--conditions", action="store_true")
    variant.add_argument("--blue", action="store_true", help="Include AI settings for Blue Players")
    parser.add_argument("--write", type=Path, help="New map directory")
    args = parser.parse_args()
    if args.write:
        root = args.source.resolve()
        write_map(root, args.write, build(root, args.conditions, args.blue))
    else:
        inspect(args.source, args.conditions, args.blue)
