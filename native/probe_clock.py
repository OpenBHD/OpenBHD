"""Compare retail BMS countdowns, event dependencies and variable watches."""
import argparse
from itertools import groupby
from pathlib import Path
import struct

from probe_humvee import mission, write_map


def build(root, spacing, count):
    doc = mission.load(root, "BH00").new("Event clock")
    doc.save_limit = 4
    mark = [[0, 35, 0, 1, 1, -1, -1, 0]]
    if count:
        doc.events = [mission.Event(delay=2048 * 65536, actions=mark) for _ in range(count)]
        return doc
    # The 57-row validation map starts with a timer. The longer captures
    # retain the blank first event from the editor.
    if spacing == 23:
        doc.events = []
    for i in range(1, 20 if spacing == 23 else 61):
        index = len(doc.events)
        doc.events.append(mission.Event(delay=i * spacing * 65536,
                                        actions=[[0, 5, 1, i, 2, -1, -1, 0]]))
        for test in ([0, 3, 0, index, -1, -1, -1, 0], [0, 4, 1, i, 2, -1, -1, 0]):
            doc.events.append(mission.Event(triggers=[test], actions=mark))
    return doc


def inspect(path, doc):
    data = path.read_bytes()
    if len(data) < 1064 or data[4:20].lower() != b"701bspbhd_00.bms":
        raise ValueError("Expected a Weapons Range South save")
    base, count, size = struct.unpack_from("<III", data, 520)
    if count != len(doc.events) or size != 24 or base < 1064 or base + count * size > len(data):
        raise ValueError("Invalid event table")
    end = base + count * size
    for table, field in ((536, "triggers"), (552, "actions")):
        rows = [r for event in doc.events for r in getattr(event, field)]
        offset, n, stride = struct.unpack_from("<III", data, table)
        expected = b"".join(struct.pack("<8i", *r) for r in rows)
        if (offset, n, stride) != (end, len(rows), 32) or data[offset:offset+n*stride] != expected:
            raise ValueError(f"Unexpected {field}")
        end += n * stride
    flags, pending = [], []
    for i, event in enumerate(doc.events):
        left, total, flag, tests, actions = struct.unpack_from("<HHBBB", data, base + i * size + 16)
        if (total << 16 != event.delay or left > total or flag > 1 or
                (tests, actions) != (len(event.triggers), len(event.actions))):
            raise ValueError(f"Invalid clock record {i}")
        flags.append(flag)
        if left:
            pending.append((i, total - left))
    tick, = struct.unpack_from("<I", data, 80)
    print(path.name, "tick", tick)
    if any(event.triggers for event in doc.events):
        start = int(not doc.events[0].actions)
        print("sources", sum(flags[start::3]), "event watches", sum(flags[start+1::3]),
              "variable watches", sum(flags[start+2::3]))
    for elapsed, entries in groupby(pending, lambda row: row[1]):
        indices = [i for i, _ in entries]
        print("pending", len(indices), "first", indices[0], "last", indices[-1],
              "elapsed", elapsed)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("game", type=Path)
    parser.add_argument("saves", type=Path, nargs="*")
    parser.add_argument("--write", type=Path)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--spacing", type=int, choices=(11, 16, 23), default=16)
    mode.add_argument("--timers", type=int, choices=(53, 60, 181))
    args = parser.parse_args()
    if not args.write and not args.saves:
        parser.error("Provide saves or an output directory")
    document = build(args.game, args.spacing, args.timers)
    for path in args.saves:
        inspect(path, document)
    if args.write:
        write_map(args.game, args.write, document)
