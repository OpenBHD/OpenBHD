"""Build three Weapons Range lanes to test the last order in BH17 event 68."""
import argparse
from pathlib import Path
import struct

from probe_humvee import mission, write_map


def build(root, delayed=False):
    doc = mission.load(root, "BH00").new("Foot orders")
    doc.save_limit = 4
    source = mission.load(root, "BH17")
    markers = sorted((obj for obj in source.objects if obj.type == 6005 and obj.route == 23),
                     key=lambda obj: obj.waypoint)
    if [obj.waypoint for obj in markers] != list(range(12)):
        raise ValueError("Expected BH17 list 23 ending at point 11")
    doc.events = []
    for lane, (ssn, point) in enumerate(((4242, 0), (4240, None), (4235, 12))):
        actor, = (obj for obj in source.objects if obj.id == ssn)
        x = 1210 + lane * 36
        route = 23 + lane
        doc.objects.append(actor.edited(x=x, y=210, z=31, heading=0, group=0, route=0, attributes=0))
        for i, marker in enumerate(markers):
            doc.add(marker, x=x, y=265 - 10*i, z=31, route=route, waypoint=i, waypointDistance=2)
        struct.pack_into("<I", doc._metadata, route * mission.ROUTE_BYTES, 1)
        actions = [] if point is None else [[0, 19, 0, ssn, route, point, -1, 0]]
        actions.append([0, 5, 1, lane + 1, 2, -1, -1, 0])
        doc.events.append(mission.Event(actions=actions, delay=12 * 64 * 65536 if delayed else 0))
        doc.events.append(mission.Event(triggers=[[0, 4, 1, lane + 1, 2, -1, -1, 0]],
                                        actions=[[0, 35, 0, 1, 1, -1, -1, 0]]))
    doc._replace(sorted(doc.objects, key=lambda obj: obj.partition))
    return doc


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("root", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--delayed", action="store_true")
    args = parser.parse_args()
    write_map(args.root, args.output, build(args.root, args.delayed))
