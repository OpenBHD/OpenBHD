"""Create an isolated Weapons Range contact test or inspect its original F5 save."""
import argparse
from pathlib import Path
import struct
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from native import mission
from pff import files


def build(root, north, south, fov, offset):
    m = mission.load(root, "BH00").new("Vehicle contact test")
    m.save_limit = 4
    objects = {o.id: o for o in mission.load(root, "BH01").objects}
    if objects[9].type != 1226 or objects[1765].type != 1698:
        raise ValueError("Expected the original BH01 Humvee and RPG soldier")
    mark = [0, 35, 0, 1, 1, -1, -1, 0]
    m.events = [mission.Event(actions=[mark])]
    for i, distance in enumerate((north, south)):
        direction = 1 - 2 * i
        y = 161 + direction * 48 + (0 if i else offset)
        for source, ssn, group, pos in ((9, 200+i, 4+i, y + direction * distance),
                                        (1765, 300+i, 40+i, y)):
            template = objects[source]
            raw = bytearray(template.raw)
            struct.pack_into("<H", raw, 8, ssn)
            obj = mission.Object(template.partition, bytes(raw)).edited(
                x=1254, y=pos, z=31, heading=165 if i else 15, group=group,
                route=0, attackDistance=140, fov=fov,
                attributes=1 << 21 if source == 9 and not i else 0)
            m.objects.append(obj)
        for kind in (1, 2, 13):
            test = [0, 1, kind, 40+i, 4+i, -1, -1, 0]
            m.events.append(mission.Event(triggers=[test], actions=[mark]))
    m.objects.sort(key=lambda obj: obj.partition)
    return m


def inspect(path):
    data = path.read_bytes()
    if len(data) < 1064 or data[4:20].lower() != b"701bspbhd_00.bms":
        raise ValueError("Expected an original BH00 save")
    offset, count, size = struct.unpack_from("<III", data, 520)
    if (count, size) != (7, 24) or offset + count * size > len(data):
        raise ValueError("Expected the seven contact test events")
    flags = [data[offset + i*size + 20] for i in range(count)]
    if flags[0] != 1 or max(flags) > 1:
        raise ValueError("Unexpected event flags")
    print("Tick", struct.unpack_from("<I", data, 80)[0])
    for name, i in (("North", 1), ("South", 4)):
        print(name, "seen", flags[i], "targeted", flags[i+1], "hit", flags[i+2])


def write_map(root, output, doc):
    output.mkdir()
    archive = root / "localres.pff"
    with archive.open("rb") as f:
        for name, offset, length in files(archive):
            if name in ("spbhd_00.bin", "spbhd_00.til"):
                f.seek(offset)
                (output / name).write_bytes(f.read(length))
    doc.save(output / "spbhd_00.bms")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path, help="Game directory or saved BMX file")
    parser.add_argument("output", nargs="?", type=Path, help="New output directory")
    parser.add_argument("--north", type=int, default=40)
    parser.add_argument("--south", type=int, default=45)
    parser.add_argument("--fov", type=int, choices=(90, 180), default=90)
    parser.add_argument("--offset", type=int, choices=(0, 127), default=0)
    args = parser.parse_args()
    if args.output is None:
        inspect(args.source)
    else:
        if not all(5 <= n <= 140 for n in (args.north, args.south)):
            parser.error("Distances must be between 5 and 140 metres")
        root = args.source.resolve()
        doc = build(root, args.north, args.south, args.fov, args.offset)
        write_map(root, args.output, doc)
