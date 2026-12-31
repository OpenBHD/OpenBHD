"""Generate isolated BH00 fixtures for MED group transfers. No installed files change."""
import argparse
from pathlib import Path
import struct

from probe_humvee import mission, write_map


def build(root, same_batch):
    doc = mission.load(root, "BH00").new("Group assignments")
    doc.save_limit = 4
    template, = [o for o in mission.load(root, "BH01").objects if o.id == 1765]
    if template.type != 1698:
        raise ValueError("Expected the original BH01 soldier")
    transfers = []
    for i in range(4):
        for j in range(3):
            raw = bytearray(template.raw)
            struct.pack_into("<H", raw, 8, 301 + i*3 + j)
            actor = mission.Object(template.partition, bytes(raw))
            doc.objects.append(actor.edited(x=1240 + 3*j, y=175 + 4*i, z=31,
                                            route=0, group=20 + i*2 + (j == 2),
                                            team=1, attributes=0))
        source = 301 + i*3 if i < 2 else 20 + i*2
        transfers.append([0, 25 if i < 2 else 17, 0, source, 21 + i*2, -1, -1, 0])
    doc.objects.sort(key=lambda o: o.partition)
    kills = [[0, 2, 0, g, -1, -1, -1, 0] for g in (20, 23, 24, 27)]
    doc.events = [mission.Event(actions=transfers)]
    if same_batch:
        transfers.extend(kills)
    else:
        doc.events.append(mission.Event(triggers=[[0, 3, 0, 0, -1, -1, -1, 0]],
                                        actions=kills, delay=64*65536))
    tests = [[0, 2, 4, 301 + i, -1, -1, -1, 0] for i in range(12)]
    if same_batch:
        tests.extend([neg, 1, kind, group, -1, -1, -1, 0]
                     for group in (24, 26) for kind in (4, 5) for neg in (0, 1))
    for test in tests:
        doc.events.append(mission.Event(triggers=[test], actions=[[0, 35, 0, 1, 1, -1, -1, 0]]))
    return doc


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("root", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--same-batch", action="store_true")
    args = parser.parse_args()
    game = args.root.resolve()
    write_map(game, args.output, build(game, args.same_batch))
    (args.output / "spbhd_00.wac").touch()
