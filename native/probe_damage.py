"""Isolated hit-point thresholds for an actor. Use disposable copies only."""
import argparse
from pathlib import Path
import struct

from probe_humvee import mission, write_map


def records():
    yield [0, 2, 4, 20, -1, -1, -1, 0]
    for hp in range(1, 101):
        yield [0, 2, 6, 20, hp, -1, -1, 0]


def build(root, team, distance, actor_id, kit="BH00", incoming=False):
    doc = mission.load(root, "BH00").new("Damage check")
    doc.save_limit = 8
    if kit != "BH00":
        # Issued gear and selectable items are adjacent NUL-separated lists.
        source = mission.load(root, kit)._header
        doc._header[578:580] = source[578:580]
        doc._header[582:584] = source[582:584]
        doc._header[616:] = source[616:]
    start, = doc.objects
    doc.objects[0] = start.edited(heading=0)
    actor = next((o for o in mission.load(root, "BH01").objects
                  if o.id == actor_id and o.partition == 3), None)
    if actor is None:
        raise ValueError("Expected an actor SSN in BH01")
    raw = bytearray(actor.raw)
    struct.pack_into("<H", raw, 8, 20)
    doc.objects.append(mission.Object(actor.partition, bytes(raw)).edited(
        x=start.x, y=start.y + distance, z=start.z, heading=180, team=team,
        group=8, route=0, attackDistance=1, fov=90, alert=0, attributes=1))
    if incoming:
        doc.objects[-1] = doc.objects[-1].edited(attributes=0, attackDistance=80, fov=180)
        doc.events = []
        return doc
    mark = [[0, 35, 0, 1, 1, -1, -1, 0]]
    doc.events = [mission.Event(actions=mark)]
    for record in records():
        doc.events.append(mission.Event(triggers=[record], actions=mark))
    return doc


def lineup(root):
    """Encode actor types as SSNs for a single snapshot of starting health."""
    doc = mission.load(root, "BH00").new("Actor health")
    start, = doc.objects
    doc.objects[0] = start.edited(heading=0)
    doc.save_limit = 8
    doc.events = []
    kinds = {}
    for code in ("BH01", "TS01", "BH02", "BH03", "BH04", "TS02", "TS03", "TS04", "BH20"):
        for actor in mission.load(root, code).objects:
            if actor.partition == 3 and 1600 <= actor.type < 8000:
                kinds.setdefault(actor.type, actor)
    for i, (kind, actor) in enumerate(sorted(kinds.items())):
        raw = bytearray(actor.raw)
        struct.pack_into("<H", raw, 8, kind)
        doc.objects.append(mission.Object(actor.partition, bytes(raw)).edited(
            x=start.x + i % 10 * 3, y=start.y + 6 + i // 10 * 3, z=start.z,
            heading=180, team=2, group=8, route=0, attackDistance=1, fov=90, alert=0, attributes=1))
    return doc


def actors(data):
    if len(data) < 1064 or data[:4] != struct.pack("<I", 1064) or data[4:20].lower() != b"701bspbhd_00.bms":
        raise ValueError("Expected a Weapons Range South save")
    end = 1064
    result = {}
    for field in (248, 216, 232):
        start, count, size = struct.unpack_from("<3I", data, field)
        if start != end or size != 1460 or count > (len(data) - start) // size:
            raise ValueError("Invalid actor table")
        end += count * size
        for at in range(start, end, size):
            ssn, = struct.unpack_from("<I", data, at + 36)
            if ssn == 10000 or ssn in result:
                raise ValueError("Duplicate actor SSN")
            result[ssn], = struct.unpack_from("<h", data, at + 100)
    start, count, size = struct.unpack_from("<3I", data, 264)
    player = start + size
    if (start != end or count != 1 or size != 3656 or player + 1460 > len(data)
            or struct.unpack_from("<I", data, player + 36)[0] != 10000):
        raise ValueError("Invalid player record")
    result[10000], = struct.unpack_from("<h", data, player + 100)
    return result


def inspect(data, incoming=False):
    hp = actors(data)
    if set(hp) != {20, 10000}:
        raise ValueError("Expected a single target with SSN 20")
    tick, = struct.unpack_from("<I", data, 80)
    start, n, size, _, offset, count, stride = struct.unpack_from("<7I", data, 520)
    if incoming and n == count == 0:
        return tick, hp[10000], hp[20], None, None
    expected = b"".join(struct.pack("<8i", *r) for r in records())
    if ((n, size, count, stride) != (102, 24, 101, 32) or
            start < 1064 or start + n * size != offset or data[offset:offset + len(expected)] != expected):
        raise ValueError("Unexpected damage probe tables")
    flags = data[start + 20:offset:size]
    if flags[0] != 1 or max(flags) > 1 or list(flags[2:]) != sorted(flags[2:], reverse=True):
        raise ValueError("Inconsistent damage thresholds")
    return tick, hp[10000], hp[20], flags[1], sum(flags[2:])


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path, help="Game directory or an F5 save")
    parser.add_argument("output", nargs="?", type=Path, help="New probe directory")
    parser.add_argument("--team", type=int, choices=(1, 2), default=2)
    parser.add_argument("--actor", type=int, default=143, help="Actor SSN in BH01")
    parser.add_argument("--distance", type=int, choices=range(3, 41), default=6)
    parser.add_argument("--kit", default="BH00", help="Campaign loadout, for example BH02")
    parser.add_argument("--incoming", action="store_true", help="Allow the target to fire back")
    parser.add_argument("--lineup", action="store_true", help="Compare starting health by actor type")
    args = parser.parse_args()
    if args.output:
        doc = (lineup(args.source) if args.lineup else
               build(args.source, args.team, args.distance, args.actor, args.kit, args.incoming))
        write_map(args.source, args.output, doc)
    else:
        if args.source.stat().st_size > 64 * 1024 * 1024:
            parser.error("Oversized save")
        data = args.source.read_bytes()
        if args.lineup:
            for ssn, hp in sorted(actors(data).items()):
                print("type %d health %d" % (ssn, hp))
        else:
            result = inspect(data, args.incoming)
            print("tick %d player %d target %d dead %s thresholds %s" % result)
