"""Build four Weapons Range lanes for Team Sabre aircraft contact checks."""
import argparse
from pathlib import Path
import struct

from probe_humvee import mission, write_map


def build(root, explicit, flight, foliage):
    doc = mission.load(root, "BH00").new("Aircraft orders")
    doc.save_limit = 4
    source = {o.id: o for o in mission.load(root, "TS04").objects}
    if source[1449].type != 1272 or source[1856].type != 6305:
        raise ValueError("Unexpected TS04 aircraft or shooter")
    mark = [[0, 35, 0, 1, 1, -1, -1, 0]]
    doc.events = []
    for lane in range(4):
        aircraft, shooter = 100 + lane, 200 + lane
        target, group = 10 + lane, 20 + lane
        if flight:
            raw = bytearray(source[1449].raw)
            struct.pack_into("<H", raw, 8, aircraft)
            obj = mission.Object(source[1449].partition, bytes(raw))
            x = 1120 + 90 * lane
            doc.objects.append(obj.edited(x=x, y=285, z=80, heading=0, group=group, route=0))
            for wp, marker in enumerate((211, 212, 213, 216)):
                doc.add(source[marker], x=x, y=580 + 300 * wp, z=80, route=2 + lane, waypoint=wp)
            orders = [[0, 21, 32, aircraft, -1, -1, -1, 0],
                      [0, 19, 0, aircraft, 2 + lane, 0, -1, 0]]
            if lane:
                speed = (None, 0, 25, 110)[lane]
                orders.extend([[0, 21, kind, aircraft, speed, -1, -1, 0] for kind in (29, 30)])
            doc.events.append(mission.Event(actions=orders + mark))
            continue
        for template, ssn, roster, y, z in ((source[1449], aircraft, target, 285, 56),
                                          (source[1856], shooter, group, 190, 31)):
            raw = bytearray(template.raw)
            struct.pack_into("<H", raw, 8, ssn)
            obj = mission.Object(template.partition, bytes(raw))
            doc.objects.append(obj.edited(x=1120 + 90 * lane, y=y, z=z, heading=0,
                                          group=roster, route=0, fov=36))
        if foliage:
            # Rotate the offset between SSNs 1856 and 1916 to face north.
            doc.add(source[1916], x=1121.73 + 90 * lane, y=192.73,
                    z=(31.2, 30.2, 31.2, 36.32)[lane], heading=-30, group=0)
        orders = []
        if explicit or lane & 1:
            orders.append([0, 3, 45, group, lane & 1, -1, -1, 0])
        if lane & 2:
            orders.append([0, 3, 44, group, aircraft, -1, -1, 0])
        doc.events.append(mission.Event(actions=orders + mark))
        for kind in (1, 2, 13):
            contact = [0, 1, kind, group, target, -1, -1, 0]
            doc.events.append(mission.Event(triggers=[contact], actions=mark))
        dead = [0, 2, 4, aircraft, -1, -1, -1, 0]
        doc.events.append(mission.Event(triggers=[dead], actions=mark))
    doc._replace(sorted(doc.objects, key=lambda o: o.partition))
    return doc


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("game", type=Path)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--foliage", action="store_true", help="place the TS04 tree at each muzzle")
    mode.add_argument("--flight", action="store_true", help="compare default and explicit speeds")
    mode.add_argument("--explicit", action="store_true", help="set flag 45 to zero in lanes 0 and 2")
    parser.add_argument("--write", type=Path, required=True)
    args = parser.parse_args()
    write_map(args.game, args.write, build(args.game, args.explicit, args.flight, args.foliage))
