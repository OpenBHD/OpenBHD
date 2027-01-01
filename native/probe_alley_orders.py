"""Check Gasoline Alley conditions on an isolated Weapons Range map."""
import argparse
from pathlib import Path

from probe_humvee import mission, write_map


def build(root):
    doc = mission.load(root, "BH00").new("Alley orders")
    doc.save_limit = 4
    source = mission.load(root, "BH04")
    soldier = next(o for o in source.objects if o.id == 4524)
    doc.add(soldier, x=1254, y=180, z=31, team=1, group=51, route=0, attributes=0)
    for point in (1, 3):
        marker = next(o for o in source.objects
                      if o.type == 6005 and o.route == 2 and o.waypoint == point)
        doc.add(marker, x=1254, y=180, z=31, waypoint=point)
    mark = [[0, 35, 0, 1, 1, -1, -1, 0]]
    doc.events = [mission.Event(actions=[[0, 1, 0, 51, 52, 0, -1, 0]]),
                  mission.Event(triggers=[[0, 3, 0, 0, -1, -1, -1, 0]], actions=mark)]
    for test in ([1, 11, 1, 61, -1], [1, 7, 51, 2, 2]):
        for negate in (0, 1):
            doc.events.append(mission.Event(triggers=[[negate, *test, -1, 0]], actions=mark))
    return doc


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("root", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    write_map(args.root, args.output, build(args.root))
