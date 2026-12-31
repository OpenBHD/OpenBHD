"""Compare native --verify TSV against the retail archives and Python parser."""
import argparse
import math
from pathlib import Path
import struct
import subprocess

from bms import layout
from pff import files, missions


def member(archives, name):
    for path, entries in archives.items():
        if name.lower() in entries:
            offset, length = entries[name.lower()]
            with path.open("rb") as stream:
                stream.seek(offset)
                return stream.read(length)
    raise ValueError(f"Missing {name}")


def height(archives, terrain, x, y):
    name = terrain if "." in terrain else terrain + ".trn"
    fields = {}
    for line in member(archives, name).decode("latin1").splitlines():
        tokens = line.partition(";")[0].split()
        if tokens:
            fields.setdefault(tokens[0], []).extend(tokens[1:])
    side = int(fields["polytrn_sectorcount"][0])
    sectors = list(map(int, fields["polytrn_sectors"]))
    ox, oy = map(int, fields["polytrn_origin"])
    grid = member(archives, fields["polytrn_polydata"][0])
    if grid[160:164] != b"DPTH" or len(sectors) != side**2:
        raise ValueError(f"Invalid terrain {name}")

    def sector(i, axis):
        if int(fields.get("polytrn_wrap" + axis, ["0"])[0]):
            return i % side
        return min(side - 1, max(0, i))

    def sample(i, j):
        col, u = divmod(i, 512)
        row, v = divmod(j, 512)
        tile = sectors[sector(row - oy, "y") * side + sector(col - ox, "x")]
        if tile == 0:
            return 0
        a, b = divmod(tile - 1, 2)
        index = (v + b * 512) * 1024 + u + a * 512
        return struct.unpack_from("<H", grid, 164 + 2 * index)[0] / 256

    i, u = divmod(x, 65536)
    j, v = divmod(-y, 65536)
    return sum(sample(i + a, j + b) * wx * wy
               for a, wx in enumerate((65536 - u, u))
               for b, wy in enumerate((65536 - v, v))) / 65536**2


def expected(root, coop=False):
    archives = {}
    for filename in ("EXP1.PFF", "localres.pff", "resource.pff"):
        path = root / filename
        archives[path] = {k: (p, n) for k, p, n in files(path)}
    for key, data in missions(root):
        stem = key[:-4]
        code = ("BH" if stem.startswith("sp") else "TS") + stem[-2:]
        if coop:
            folder = root / "CampaignCoop" / "LAN"
            stem = "cc" + code.lower()
            data = (folder / (stem + ".bms")).read_bytes()
            if data[139] != 1 or data[4:8] != code.encode():
                raise ValueError(f"Wrong co-op map for {code}")
        records, starts, counts = layout(data)
        expected_count = 4 if coop and code != "TS02" else 1
        if len(starts) != expected_count:
            raise ValueError(f"{code} expected {expected_count} starts")
        base, triggers = layout(data, True)
        table = data[base - counts[0] * 24:base]
        payload = bytearray()
        for t, a, nt, na in struct.iter_unpack("<4xII9xBBx", table):
            for first, length in ((t, nt), (triggers + a, na)):
                pos = base + first * 32
                payload.extend(data[pos:pos + length * 32])
        path = root / ("localres.pff" if code.startswith("BH") else "EXP1.PFF")
        if coop:
            scripts = [d / (stem + ".wac") for d in (folder, folder / "HostScripts")]
            script, = [p for p in scripts if p.is_file()]
            payload.extend(script.read_bytes())
        else:
            payload.extend(member({path: archives[path]}, stem + ".wac"))
        digest = 14695981039346656037
        for byte in payload:
            digest = ((digest ^ byte) * 1099511628211) % (1 << 64)
        terrain = data[68:84].partition(b"\0")[0].decode("ascii")
        for index, start in enumerate(starts):
            coords = struct.unpack_from("<3i", data, start + 16)
            yield (code, index), (len(records), *counts, *coords, digest, height(archives, terrain, *coords[:2]))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("program", type=Path)
    parser.add_argument("game", type=Path)
    parser.add_argument("--coop", action="store_true", help="check installed Campaign Co-op starts and scripts")
    args = parser.parse_args()
    rows = dict(expected(args.game, args.coop))
    if len({code for code, _ in rows}) != 28 or ("BH00", 0) not in rows:
        raise SystemExit("Expected 28 retail maps including BH00")
    mode = "--verify-coop" if args.coop else "--verify"
    result = subprocess.check_output([args.program.resolve(), mode, args.game.resolve()], text=True)
    seen = {}
    total = len(rows)
    for line in result.splitlines():
        code, *values = line.split("\t")
        index = seen.get(code, 0)
        seen[code] = index + 1
        if (code, index) not in rows or len(values) != 9:
            raise SystemExit(f"Unexpected or duplicate row {line!r}")
        reference = rows.pop((code, index))
        actual = (*map(int, values[:-1]), float(values[-1]))
        if actual[:-1] != reference[:-1] or not math.isclose(actual[-1], reference[-1], abs_tol=.00051):
            raise SystemExit(f"{code} expected {reference}, got {actual}")
    if rows:
        raise SystemExit(f"Missing starts {list(rows)}")
    print(f"28 maps verified, including BH00 and {total} total starts")


if __name__ == "__main__":
    main()
