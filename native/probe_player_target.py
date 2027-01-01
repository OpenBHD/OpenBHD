"""Compare exclusive fire orders against a start, the player and an absent ID."""
import argparse
from pathlib import Path
import struct

from probe_humvee import mission, write_map


def build(root, reverse):
    doc = mission.load(root, "BH00").new("Player targets")
    doc.save_limit = 4
    start, = doc.objects
    raw = bytearray(start.raw)
    struct.pack_into("<H", raw, 8, 1)
    doc.objects[0] = mission.Object(start.partition, bytes(raw))
    rifle = next(o for o in mission.load(root, "BH01").objects if o.id == 143)
    mark = [[0, 35, 0, 1, 1, -1, -1, 0]]
    orders = []
    doc.events = [mission.Event(actions=orders)]
    targets = (1, 10000, 99, None)
    for i, target in enumerate(targets[::-1] if reverse else targets):
        group = 17 + i
        x = start.x + (i - 1.5) * 10
        doc.add(rifle, x=x, y=start.y + 40, z=31, heading=180, team=2,
                group=group, route=0, attackDistance=80, fov=90, alert=2, attributes=0)
        doc.add(rifle, x=x + 3, y=start.y + 30, z=31, heading=180, team=1,
                group=8, route=0, attackDistance=1, fov=90, alert=0, attributes=1)
        if target:
            orders.append([0, 47, 0, group, target, -1, -1, 0])
        for kind in (1, 2, 13):
            for other in (1, 8):
                record = [0, 1, kind, group, other, -1, -1, 0]
                doc.events.append(mission.Event(triggers=[record], actions=mark))
    return doc


def verify(doc, path, reverse):
    data = path.read_bytes()
    if len(data) < 1064 or data[4:20].lower() != b"701bspbhd_00.bms":
        raise ValueError("Expected a Weapons Range South save")
    start, count, stride, _, tests, n, size = struct.unpack_from("<7I", data, 520)
    if (count, stride, n, size) != (25, 24, 24, 32) or start + count * stride > len(data):
        raise ValueError("Unexpected event tables")
    expected = b"".join(struct.pack("<8i", *r) for e in doc.events for r in e.triggers)
    if data[tests:tests + len(expected)] != expected:
        raise ValueError("Unexpected triggers")
    flags = data[start + 20:start + count * stride:stride]
    if flags[0] != 1 or max(flags) > 1:
        raise ValueError("Unexpected event flags")
    contacts = [tuple(flags[i:i + 4]) for i in range(1, count, 6)]
    if reverse:
        contacts.reverse()
    if contacts != [(0, 0, 0, 0), (1, 0, 1, 0), (0, 0, 0, 0), (0, 1, 0, 1)]:
        raise ValueError(f"Unexpected sight and targeting flags {contacts}")
    print(path.name, "matched at tick", struct.unpack_from("<I", data, 80)[0])


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("root", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--reverse", action="store_true")
    args = parser.parse_args()
    doc = build(args.root, args.reverse)
    if args.output.is_file():
        verify(doc, args.output, args.reverse)
    else:
        write_map(args.root, args.output, doc)
