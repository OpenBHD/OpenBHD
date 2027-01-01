"""Compare the Coward order on four civilians in a disposable Weapons Range map."""
import argparse
from pathlib import Path

from probe_humvee import mission, write_map


def build(root):
    doc = mission.load(root, "BH00").new("Civilian response")
    doc.save_limit = 8
    start, = doc.objects
    civilian = next(o for o in mission.load(root, "BH01").objects if o.id == 2434)
    actions = []
    for i in range(4):
        doc.add(civilian, x=start.x + 5 * (i - 1.5), y=start.y + 9, z=31, heading=180,
                group=21+i, route=0, attributes=int(i < 2))
        actions.extend([[0, 3, 21, 21+i, int(i % 2 == 0), -1, -1, 0],
                        [0, 3, 5, 21+i, -1, -1, -1, 0]])
    doc.events = [mission.Event(actions=actions),
                  mission.Event(triggers=[[0, 3, 0, 0, -1, -1, -1, 0]],
                                actions=[[0, 35, 0, 1, 1, -1, -1, 0]])]
    return doc


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("root", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    write_map(args.root, args.output, build(args.root))
