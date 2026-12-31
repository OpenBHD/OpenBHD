"""Replay paired NPC sight and targeting checks or verify a retail F5 capture."""
import argparse
from pathlib import Path
import struct
import subprocess
import tempfile

from probe_humvee import build, mission, write_map

# Shooter IDs north and south, then target IDs. Expected forward contacts
# are recorded from retail F5 saves, independently of the native matcher.
CASES = {
    "control": (10, (60, 61, 20, 21), {1, 2, 5, 6, 13, 14, 21, 22, 25, 26, 33, 34}),
    "boundary": (12, (127, 128, 255, 256), {1, 2, 5, 6, 21, 25}),
    "swapped": (12, (128, 127, 126, 129), {1, 5, 13, 21, 22, 25, 26}),
    "high": (12, (168, 169, 132, 133), {1, 5, 21, 25}),
}
FORWARD = CASES["control"][2]


def records(ids):
    for i in range(2):
        groups = (40+i, 4+i)
        actors = (ids[i], ids[i+2])
        for kind in (1, 2, 13, 16, 17):
            for direction in (0, 1):
                for selector in (1, 2):
                    src = (groups if selector == 1 else actors)[direction]
                    dst = (groups if kind < 16 else actors)[1-direction]
                    yield [0, selector, kind, src, dst, -1, -1, 0]
    for i in range(2):
        yield [0, 2, 4, ids[i+2], -1, -1, -1, 0]
        yield [0, 2, 6, ids[i+2], 1, -1, -1, 0]
        yield [0, 2, 5, ids[i], -1, -1, -1, 0]


def paired(root, distance, ids):
    doc = build(root, distance, distance, 180, 0)
    rifle = next(o for o in mission.load(root, "BH01").objects if o.id == 143)
    replacements = dict(zip((300, 301, 200, 201), ids))
    for index, o in enumerate(doc.objects):
        if o.id not in replacements:
            continue
        # Retain the northern RPG soldier. Give the southern shooter a
        # rifle and make both targets blind so they cannot initiate combat.
        template = o if o.id == 300 else rifle
        raw = bytearray(template.raw)
        struct.pack_into("<H", raw, 8, replacements[o.id])
        actor = mission.Object(template.partition, bytes(raw))
        if o.id != 300:
            actor = actor.edited(x=o.x, y=o.y, z=o.z, heading=o.heading, team=o.team,
                                 group=o.group, route=0, attackDistance=80, fov=90,
                                 alert=2, attributes=int(o.id in (200, 201)))
        doc.objects[index] = actor
    doc.objects.sort(key=lambda o: o.partition)
    doc.events = doc.events[:1]
    for record in records(ids):
        doc.events.append(mission.Event(triggers=[record], actions=doc.events[0].actions))
    return doc


def retail(path, ids):
    data = path.read_bytes()
    if len(data) < 1064 or data[4:20].lower() != b"701bspbhd_00.bms":
        raise ValueError("Expected a Weapons Range South save")
    start, n, size, _, offset, count, stride = struct.unpack_from("<7I", data, 520)
    if ((n, size, count, stride) != (47, 24, 46, 32) or
            start + n*size > len(data) or offset + count*stride > len(data)):
        raise ValueError("Invalid contact probe tables")
    expected = b"".join(struct.pack("<8i", *r) for r in records(ids))
    if data[offset:offset+len(expected)] != expected:
        raise ValueError("Save does not match the selected probe")
    flags = data[start+20:start+n*size:size]
    if max(flags) > 1:
        raise ValueError("Invalid event flags")
    return {i for i, flag in enumerate(flags) if flag}


def simulate(root, trace, distance, ids):
    with tempfile.TemporaryDirectory() as tmp:
        path = Path(tmp) / "spbhd_00.bms"
        paired(root, distance, ids).save(path)
        rows = subprocess.check_output(
            [trace, root, path, "BH00", "1", "180", str(ids[0]), "trace"],
            text=True, timeout=45).splitlines()
    if len(rows) != 181 or rows[-1].split()[7] != "0":
        raise ValueError("Incomplete trace or unsupported events")
    return {int(e.split(":")[0]) for row in rows
            for e in row.split("|")[1].split() if e.endswith(":2")}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path, help="Game directory or original save")
    parser.add_argument("--case", choices=CASES)
    action = parser.add_mutually_exclusive_group()
    action.add_argument("--trace", type=Path, help="Editor trace executable")
    action.add_argument("--write", type=Path, help="New probe directory")
    args = parser.parse_args()
    if not args.trace and not args.case:
        parser.error("Select --case for retail checks")
    source = args.source.resolve()
    for name in [args.case] if args.case else CASES:
        distance, ids, expected = CASES[name]
        if args.write:
            write_map(source, args.write, paired(source, distance, ids))
            return
        fired = (simulate(source, args.trace.resolve(), distance, ids)
                 if args.trace else retail(source, ids))
        checked = FORWARD | {0, 43, 46}
        failures = (fired & checked) ^ (expected | {0, 43, 46})
        if failures:
            raise SystemExit(f"{name} mismatched events {sorted(failures)}")
        print(name, "passed. Other fired events", sorted(fired - checked))


if __name__ == "__main__":
    main()
