"""Place the Valiant Soldiers generator house facing the range spawn."""
import argparse
from pathlib import Path

from probe_humvee import mission, write_map


def build(root):
    doc = mission.load(root, "BH00").new("Generator house")
    doc.save_limit = 4
    start, = doc.objects
    doc.objects[0] = start.edited(heading=0)
    house, = (o for o in mission.load(root, "BH17").objects if o.type == 1132)
    doc.add(house, x=start.x + 1.75, y=start.y + 10, z=start.z, heading=180)
    doc.events = [mission.Event(actions=[[0, 35, 0, 1, 1, -1, -1, 0]])]
    return doc


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("root", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    write_map(args.root, args.output, build(args.root))
