"""Recreate the two filmed BH00 launcher trials or run the native timing check."""
import argparse
import csv
from pathlib import Path
import subprocess
import tempfile

from probe_contacts import paired
from probe_humvee import build, write_map


def setup(root, vehicle):
    if vehicle:
        doc = build(root, 38, 38, 90, 0)
        camera = dict(x=1207, y=224, z=31, heading=53)
    else:
        doc = paired(root, 10, (60, 61, 20, 21))
        camera = dict(x=1242, y=205, z=31, heading=65)
    start, = [i for i, obj in enumerate(doc.objects) if obj.type == 6001]
    doc.objects[start] = doc.objects[start].edited(**camera)
    return doc


def check(trace, root, vehicle):
    with tempfile.TemporaryDirectory() as tmp:
        path = Path(tmp) / "spbhd_00.bms"
        setup(root, vehicle).save(path)
        result = subprocess.check_output([trace, root, path], text=True, timeout=90)
    shooter = "300" if vehicle else "60"
    launches = [float(row["seconds"]) for row in csv.DictReader(result.splitlines())
                if row["type"] == "launch" and row["ssn"] == shooter]
    # Retail ends the infantry encounter on shot two. Compare cadence
    # only while the reference shooter still has the same target.
    reference = [2.10, 25.90, 49.70] if vehicle else [2.00, 25.85]
    print(result, end="")
    if len(launches) < len(reference) or any(abs(a-b) > .5 for a, b in zip(launches, reference)):
        raise SystemExit(f"Unexpected firing times for SSN {shooter}: {launches}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("game", type=Path)
    action = parser.add_mutually_exclusive_group(required=True)
    action.add_argument("--write", type=Path, help="New directory for the two test maps")
    action.add_argument("--trace", type=Path, help="Path to trace_launcher")
    args = parser.parse_args()
    game = args.game.resolve()
    if args.write:
        args.write.mkdir()
    for name in ("infantry", "vehicle"):
        if args.write:
            write_map(game, args.write / name, setup(game, name == "vehicle"))
        else:
            check(args.trace.resolve(), game, name == "vehicle")
