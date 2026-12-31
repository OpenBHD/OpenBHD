"""Build a detached Weapons Range South radar calibration mission.

Load the generated files in a disposable retail game directory only.
The player and contacts are moved together into a clear patch of terrain.
"""
import argparse
import csv
from pathlib import Path
import struct

from bms import layout
from pff import files

# Preserve original models, teams, object headings and serial numbers.
# Offsets are metres right and ahead of the observer, facing north.
CONTACTS = [
    (4613, 2044, -30, 39), (4612, 2045, -10, 39),
    (4522, 4091, 10, 39), (4617, 1902, 30, 39),
    (4565, 1125, -39, 19), (4566, 1165, -19, 19),
    (4611, 1186, 19, 19), (4588, 1887, 39, 19),
    (2532, 1111, -45, -4), (2539, 1112, -25, -4),
    (4739, 1114, 25, -4), (4881, 1132, 45, -4),
    (4580, 1254, -39, -24), (4654, 1226, -19, -24),
    (5089, 1276, 19, -24), (5088, 1879, 39, -24),
    (4741, 2044, -17, -44), (4858, 2045, 17, -44),
]


# Alternate panels change the type and set the team byte to zero.
# Other placement properties, including serial numbers, stay intact.
PANELS = {
    "original": [item[1] for item in CONTACTS],
    "equipment": [2041, 2042, 2044, 2045, 1868, 1869, 1871, 1877, 1879,
                  1880, 1881, 1882, 1887, 1901, 1902, 4091, 1253, 1254],
    "vehicles": [1220, 1221, 1234, 1251, 1253, 1254, 1257, 1258, 1259,
                 1261, 1265, 1266, 1283, 1285, 1286, 1290, 1226, 1276],
}


def generate(game, out, panel):
    archive = game / "localres.pff"
    data = {}
    with archive.open("rb") as src:
        for name, start, size in files(archive):
            if name in {"spbhd_00." + ext for ext in ("bms", "bin", "wac", "til")}:
                src.seek(start)
                data[name] = bytearray(src.read(size))
    if len(data) != 4:
        raise ValueError("Incomplete range mission")
    b = data["spbhd_00.bms"]
    records, starts, _ = layout(b)
    player, = starts
    x, y = 1254, 540
    zoom, = struct.unpack_from("<f", b, 572)
    if zoom != .25:
        raise ValueError("Unexpected radar zoom")
    struct.pack_into("<ii", b, player+16, x*65536, y*65536)
    struct.pack_into("<h", b, player+52, 0)
    rows = []
    for (ssn, expected, dx, dy), model in zip(CONTACTS, PANELS[panel], strict=True):
        offset, = [r for r in records if struct.unpack_from("<H", b, r+8)[0] == ssn]
        if struct.unpack_from("<H", b, offset)[0] != expected:
            raise ValueError(f"Unexpected object at SSN {ssn}")
        struct.pack_into("<ii", b, offset+16, (x+dx)*65536, (y+dy)*65536)
        if panel != "original":
            struct.pack_into("<H", b, offset, model)
            b[offset+67] = 0
        rows.append((ssn, model, 916+round(dx*88/60), 604-round(dy*88/60)))
    # Keep the calibration position inside the mission boundary.
    end = records.stop
    area, = [p for p in range(end+20096, min(len(b)-31, end+32768), 32)
             if struct.unpack_from("<i", b, p)[0] == 50 and b[p+28:p+32] == b"\x01\0\0\0"]
    struct.pack_into("<4i", b, area+4, (x-65)*65536, (x+65)*65536,
                     (y-65)*65536, (y+65)*65536)
    out.mkdir(parents=True, exist_ok=False)
    for name, payload in data.items():
        (out / name).write_bytes(payload)
    with (out / "contacts.tsv").open("w", newline="") as stream:
        writer = csv.writer(stream, delimiter="\t")
        writer.writerow(("ssn", "type", "x", "y"))
        writer.writerows(rows)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("game", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--panel", choices=PANELS, default="original")
    args = parser.parse_args()
    generate(args.game, args.output, args.panel)
