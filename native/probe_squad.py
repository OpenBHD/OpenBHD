"""Compare TS01 Blue Players orders in isolated copies of Weapons Range South."""
import argparse
from pathlib import Path

from probe_humvee import mission, write_map


def build(root, mode, route):
    doc = mission.load(root, "BH00").new("Squad orders")
    doc.save_limit = 4
    source = {o.id: o for o in mission.load(root, "TS01").objects}
    transfers, orders = [], []
    if mode:
        orders.append([0, 3, 28, 1, mode, -1, -1, 0])
    for i, kind in enumerate((6200, 6218, 6217)):
        actor = source[32 + i]
        if (actor.type, actor.group, actor.team) != (kind, 6, 1):
            raise ValueError("Expected the original TS01 squad")
        doc.objects.append(actor.edited(x=1240 + i * 4, y=175, z=31, heading=0))
        transfers.append([0, 25, 0, actor.id, 1, -1, -1, 0])
        orders.append([0, 19, 0, actor.id, route, 0, -1, 0])
    markers = (578, 607, 620) if route == 18 else (574, 611, 623)
    for i, index in enumerate(markers):
        point = source[index]
        if (point.type, point.route, point.waypoint) != (6005, route, i):
            raise ValueError("Expected the original TS01 route markers")
        doc.objects.append(point.edited(x=1244, y=205 + i * 30, z=31))
    doc._replace(sorted(doc.objects, key=lambda o: o.partition))
    doc.events = [mission.Event(actions=transfers),
                  mission.Event(triggers=[[0, 3, 0, 0, -1, -1, -1, 0]],
                                actions=orders, delay=64 * 65536),
                  mission.Event(triggers=[[0, 3, 0, 1, -1, -1, -1, 0]],
                                actions=[[0, 35, 0, 1, 1, -1, -1, 0]])]
    return doc


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("root", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--mode", type=int, choices=(0, 1, 5), required=True,
                        help="Use zero for the control without an AI order")
    parser.add_argument("--route", type=int, choices=(18, 19), default=18)
    args = parser.parse_args()
    root = args.root.resolve()
    write_map(root, args.output, build(root, args.mode, args.route))
    (args.output / "spbhd_00.wac").touch()
