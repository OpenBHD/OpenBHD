"""Compare the Gasoline Alley exclusive order with ordinary acquisition."""
import argparse
from pathlib import Path

from probe_humvee import mission, write_map


def build(root):
    doc = mission.load(root, "BH00").new("Alley fire")
    doc.save_limit = 4
    start, = doc.objects
    actors = {o.id: o for o in mission.load(root, "BH04").objects}
    mark = [[0, 35, 0, 1, 1, -1, -1, 0]]
    orders = []
    doc.events = [mission.Event(actions=orders)]
    for lane in range(3):
        x = start.x + 14 * (lane - 1)
        group = 17 + lane
        target = doc.add(actors[4577], x=x, y=start.y+15, z=34, group=24+lane)
        target_id = doc.objects[target].id
        shooter = doc.add(actors[4576], x=x, y=start.y+45, z=31, group=group,
                          heading=180, team=2, attributes=0, alert=2, attackDistance=90)
        ssn = doc.objects[shooter].id
        doc.add(actors[4524], x=x+3, y=start.y+32, z=31, heading=180, team=1,
                group=8, route=0, attackDistance=1, attributes=1)
        orders.append([0, 24, 0, target_id, 1, -1, -1, 0])
        if lane != 2:
            orders.append([0, 43, 0, ssn, target_id, -1, -1, 0])
        if lane == 0:
            orders.append([0, 21, 45, ssn, 1, -1, -1, 0])
        for kind in (1, 2, 13):
            for other in (24+lane, 8, 1):
                test = [0, 1, kind, group, other, -1, -1, 0]
                doc.events.append(mission.Event(triggers=[test], actions=mark))
    return doc


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("root", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    write_map(args.root, args.output, build(args.root))
