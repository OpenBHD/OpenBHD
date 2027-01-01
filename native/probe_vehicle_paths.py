"""Build two local Weapons Range lanes to compare TS03 vehicle waypoint orders."""
import argparse
from pathlib import Path
import struct

from probe_humvee import mission, write_map


def build(root, variant):
    doc = mission.load(root, "BH00").new("Route order")
    doc.save_limit = 4
    source = mission.load(root, "TS03")
    marker = next(o for o in source.objects if o.type == 6005 and o.route == 65)
    for lane in range(2):
        ssn = 1142 if variant == "default" and lane else 1281
        actor, = [o for o in source.objects if o.id == ssn]
        x = 1220 + 56 * lane
        group = 11 + lane
        route = 65 + lane
        doc.add(actor, x=x, y=173, z=31, heading=0, group=group, route=0, attributes=0)
        for j, (dx, dy) in enumerate(((0, 40), (15, 70), (32, 15))):
            number = j if lane and variant != "default" else 0
            doc.add(marker, x=x + dx, y=173 + dy, z=31, route=route,
                    waypoint=number, waypointDistance=4)
        struct.pack_into("<I", doc._metadata, route * mission.ROUTE_BYTES, 1)
        actions = [[0, 1, 0, group, route, 0, -1, 0]]
        if variant != "default":
            speed = 30 if variant == "reverse" else 20
            actions.append([0, 11, 0, group, speed, -1, -1, 0])
        doc.events.append(mission.Event(actions=actions))
    if variant == "reverse":
        # Change only the directory order, keeping marker IDs and coordinates.
        at = 65 * mission.ROUTE_BYTES + 8
        if struct.unpack_from("<3I", doc._metadata, at) != (1, 2, 3):
            raise ValueError("Unexpected marker order")
        struct.pack_into("<3I", doc._metadata, at, 3, 2, 1)
    return doc


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("game", type=Path)
    parser.add_argument("variant", choices=("numbered", "reverse", "default"))
    parser.add_argument("--write", type=Path, required=True)
    args = parser.parse_args()
    write_map(args.game, args.write, build(args.game, args.variant))
