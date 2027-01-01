"""Test the native simulator on a new map using the Weapons Range terrain."""
from pathlib import Path
import subprocess
import sys
import tempfile

from probe_humvee import build


def run(game, trace):
    # Check visibility and acquisition separately from live damage. A shot
    # or blast can set other latches after the initial acquisition.
    for north, south, offset, expected in (
        (38, 38, 127, {1, 2, 4, 5}),
        (40, 45, 0, {1, 2}),
        (42, 41, 0, set()),
        (118, 95, 0, set()),
    ):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "spbhd_00.bms"
            m = build(game, north, south, 180 if north >= 42 else 90, offset)
            m.save(path)
            result = subprocess.run([trace, game, path, "BH00", "1", "180", "300", "trace"],
                                    check=True, timeout=45, text=True, stdout=subprocess.PIPE)
            rows = result.stdout.splitlines()
            assert len(rows) == 181 and rows[-1].split()[7] == "0"
            fired = {int(e.split(":")[0]) for row in rows for e in row.split("|")[1].split()
                     if e.endswith(":2")}
            assert 0 in fired and fired & {1, 2, 4, 5} == expected, (north, south, fired)
            print(north, south, "seen and targeted passed, hit events", sorted(fired & {3, 6}))


if __name__ == "__main__":
    run(Path(sys.argv[1]).resolve(), Path(sys.argv[2]).resolve())
