"""Run with python3 native/playtest_tests.py PROGRAM GAME [--wine]."""
import argparse
from pathlib import Path
import struct
import subprocess
import tempfile

from bms import STRIDE, layout
from pff import files


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("program", type=Path)
    parser.add_argument("game", type=Path)
    parser.add_argument("--wine", action="store_true")
    args = parser.parse_args()
    game = args.game.resolve()
    command = [str(args.program.resolve())]
    root = str(game)
    if args.wine:
        command.insert(0, "wine")
        root = subprocess.check_output(["winepath", "-w", root], text=True).strip()
    archive = game / "localres.pff"
    entries = {key: (offset, size) for key, offset, size in files(archive)}

    def read(name):
        offset, size = entries[name]
        with archive.open("rb") as src:
            src.seek(offset)
            return src.read(size)

    with tempfile.TemporaryDirectory() as folder:
        bms = Path(folder) / "Test map.bms"
        script = bms.with_suffix(".wac")

        def run(*options, error=False):
            result = subprocess.run(
                [*command, "--playtest", root, bms.name, *options, "--validate"],
                cwd=folder, capture_output=True, text=True, timeout=60)
            assert result.returncode == int(error), (options, result)
            return result.stderr if error else result.stdout

        base = ("--base", "BH01")
        data = read("spbhd_01.bms")
        bms.write_bytes(data)
        assert "WAC bytes 0" in run(*base)
        script.write_bytes(read("spbhd_01.wac"))
        assert f"WAC bytes {script.stat().st_size}" in run(*base)
        assert "Missing playtest" in run("missing.wac", *base, error=True)
        assert "not installed" in run("--base", "BH99", error=True)
        assert "Requested start" in run(*base, "--start", "2", error=True)
        assert "Usage" in run(*base, "--start", "0", error=True)

        # Synthetic new starts appended to the actor partition in this temporary copy.
        records, starts, _ = layout(data)
        actor = bytearray(data[starts[0]:starts[0] + STRIDE])
        edited = bytearray(data)
        count, = struct.unpack_from("<I", edited, 176)
        for n in range(2, 6):
            struct.pack_into("<H", actor, 8, 64000 + n)
            end = records.stop + (n - 2) * STRIDE
            edited[end:end] = actor
            struct.pack_into("<I", edited, 176, count + n - 1)
            bms.write_bytes(edited)
            if n <= 4:
                assert f"SSN {64000 + n}" in run(*base, "--start", str(n))
            else:
                assert "Too many player starts" in run(*base, error=True)
        bms.write_bytes(data[:500])
        assert "Expected BMS" in run(*base, error=True)
        bms.write_bytes(data)
        host = Path(folder) / "HostScripts"
        host.mkdir()
        copy = host / script.name
        copy.write_bytes(b"")
        assert "Two matching" in run(*base, error=True)
        assert "WAC bytes 0" in run(str(copy.relative_to(folder)), *base)
        script.unlink()
        assert "WAC bytes 0" in run(*base)
        print("Playtest files, script selection and spawn validation passed")


if __name__ == "__main__":
    main()
