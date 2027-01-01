"""Reproduce missing actor tests from Valiant Soldiers on the retail range."""
import argparse
from pathlib import Path

from probe_humvee import mission, write_map


def build(root):
    doc = mission.load(root, "BH00").new("Missing conditions")
    doc.save_limit = 4
    source = mission.load(root, "BH17")
    marker, = (o for o in source.objects if o.type == 6005 and o.route == 33 and o.waypoint == 1)
    doc.add(marker, x=1255, y=165, z=31)
    mark = [[0, 35, 0, 1, 1, -1, -1, 0]]
    doc.events = [mission.Event(actions=mark)]
    for kind, test, ssn, target, point in (
            (2, 7, 3500, 31, 5), (2, 7, 3500, 33, 1),
            (2, 2, 5139, 1, -1), (1, 10, 1, 70, -1)):
        for negated in (0, 1):
            condition = [negated, kind, test, ssn, target, point, -1, 0]
            doc.events.append(mission.Event(triggers=[condition], actions=mark))
        either = [[2, kind, test, ssn, target, point, -1, 0], [0, 3, 0, 0, -1, -1, -1, 0]]
        doc.events.append(mission.Event(triggers=either, actions=mark))
    return doc


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("root", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    write_map(args.root, args.output, build(args.root))
