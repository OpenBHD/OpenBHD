"""Exercise the standalone tool on generated fixtures and optional local campaigns."""
import argparse
from pathlib import Path
import re
import struct
import subprocess
import sys
from tempfile import TemporaryDirectory

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from pff import files, missions


def fixture(missing=False):
    data = bytearray(616 + 176 + 20096)
    data[:4] = b"BMS\x11"
    struct.pack_into("<I", data, 164, 1)
    struct.pack_into("<H", data, 616, 6001)
    if missing:
        struct.pack_into("<I", data, 180, 1)
        data.extend(struct.pack("<3I", 1, 1, 0))
        data.extend(bytes(21) + bytes([1, 0, 0]))
        data.extend(struct.pack("<8i", 0, 3, 0, 12, -1, -1, -1, 0))
    else:
        data.extend(bytes(12))
    return data + bytes(4)


def vehicle_path(indices=(3, 1, 2), flags=1, ids=(11, 12, 13), point=0):
    data = bytearray(616 + 5 * 176 + 20096)
    data[:4] = b"BMS\x11"
    struct.pack_into("<5I", data, 164, 1, 0, 4, 0, 1)
    struct.pack_into("<H", data, 616, 1276)
    struct.pack_into("<H", data, 624, 19)
    data[616 + 72] = 3
    data[616 + 109:616 + 115] = b"G_Jeep"
    struct.pack_into("<H", data, 616 + 176, 6001)
    for i, ssn in enumerate(ids, 2):
        pos = 616 + 176 * i
        struct.pack_into("<H", data, pos, 6005)
        struct.pack_into("<H", data, pos + 8, ssn)
        data[pos + 73] = 5
    pos = 616 + 5 * 176 + 5 * 136
    struct.pack_into("<2I", data, pos, flags, len(indices))
    for i, index in enumerate(indices):
        struct.pack_into("<I", data, pos + 8 + i * 4, index)
    data.extend(struct.pack("<3I", 1, 0, 1))
    data.extend(bytes(22) + bytes([1, 0]))
    data.extend(struct.pack("<8i", 0, 1, 0, 3, 5, point, -1, 0))
    return data + bytes(4)


def check(binary, folder, game):
    def run(data, script=None, status=(0,), options=()):
        path = folder / "Test map.bms"
        path.write_bytes(data)
        command = [binary, *options, path]
        if script is not None:
            sidecar = path.with_suffix(".wac")
            sidecar.write_bytes(script)
            command.append(sidecar)
        result = subprocess.run(command, text=True, capture_output=True, timeout=30)
        text = result.stdout + result.stderr
        assert result.returncode in status, (result.returncode, text[:300])
        assert path.read_bytes() == data
        if script is not None:
            assert sidecar.read_bytes() == script
        for offset, row in re.findall(r"^  \w+ at byte (\d+): (.+)$", text, re.M):
            assert struct.unpack_from("<8i", data, int(offset)) == tuple(map(int, row.split()))
        return text

    run(fixture())
    run(vehicle_path())
    empty = vehicle_path()
    offset = 616 + 5 * 176 + 57 * 136
    struct.pack_into("<i", empty, len(empty) - 20, 57)
    assert "BMS event 0" in run(empty, status=(1,))
    struct.pack_into("<I", empty, offset, 1)
    run(empty)
    struct.pack_into("<I", empty, offset + 8, 3)
    assert "BMS event 0" in run(empty, status=(1,))
    for broken in (vehicle_path((1, 1, 3)), vehicle_path((1, 2)), vehicle_path((0, 2, 3)),
                   vehicle_path((1, 2, 0xffffffff)), vehicle_path(flags=0),
                   vehicle_path(ids=(11, 11, 13)), vehicle_path(point=1), vehicle_path(point=-1)):
        assert "BMS event 0" in run(broken, status=(1,))
    shared = fixture()
    shared[139] = 1
    run(shared, options=("--coop", "TS02"))
    run(shared, options=("--playtest", "BH01"))
    assert "start count" in run(shared, status=(2,), options=("--coop", "BH01"))
    assert "base mission ID" in run(shared, status=(2,), options=("--base", "ZZ11"))
    run(fixture(), b'if past(3) and\r\n; note\r\n never() then\r\n text(";/")\r\nendif')
    assert "BMS v17" in run(b"bad", status=(2,))
    assert "missing event 12" in run(fixture(True), status=(1,))
    assert "WAC line 3" in run(fixture(), b"if never() then\n; note\nbadop()\nendif", (1,))
    assert "WAC line 1" in run(fixture(), b"if never() then", (1,))
    assert "repeated else" in run(fixture(), b"if never() then\nelse\nelse\nendif", (1,))
    assert "line 2" in run(fixture(), b"; note\n\0", (1,))
    assert "line 2" in run(fixture(), b"; note\nif bogus() then\nendif", (1,))
    assert "incomplete continued" in run(fixture(), b"if past(4) and\n", (1,))
    bad = b"if never and\n; note\n not missing(5) then\nnoop()\nendif"
    report = run(fixture(), bad, (1,), ("--base", "BH01"))
    assert "BH01 WAC line 3 block 1: invalid or unsupported condition (missing)" in report
    assert "BH01 WAC line 4 block 1:" in report and "disabled WAC blocks 1" in report
    assert "block 2" in run(fixture(), b"if never then\nelse if wrong then\nendif\nendif", (1,))
    assert "block 0: missing endif" in run(fixture(), b"if unknown then", (1,))
    assert "private" not in run(fixture(), b'"private text"()', (1,))
    assert "limit" in run(fixture(), b"if never then\n" * 32, (1,))
    print("Generated input checks passed")
    if not game:
        return
    count = disabled = blocks = 0
    for name, data in missions(game):
        archive = game / ("localres.pff" if name.startswith("sp") else "EXP1.PFF")
        filename = name[:-4] + ".wac"
        with archive.open("rb") as source:
            (offset, size), = [(p, n) for k, p, n in files(archive) if k == filename]
            source.seek(offset)
            script = source.read(size)
        code = ("BH" if name.startswith("sp") else "TS") + name[-6:-4]
        text = run(data, script, (0, 1), ("--base", code))
        events, wac = map(int, re.search(r"disabled BMS events (\d+), disabled WAC blocks (\d+)", text).groups())
        assert text.count("BMS event ") == events
        if wac:
            assert "WAC line " in text, name
        count += 1
        disabled += events
        blocks += wac
    result = subprocess.run([binary, "--campaign-wac", game], text=True,
                            capture_output=True, timeout=90)
    assert result.returncode == int(blocks > 0), result.stderr
    diagnostics = re.findall(r"^(\w{4}) WAC line \d+ block (\d+):", result.stdout, re.M)
    assert len(set(diagnostics)) == blocks
    assert f"{count} maps, {blocks} disabled WAC blocks" in result.stdout
    result = subprocess.run([binary, "--campaign-bms", game], text=True,
                            capture_output=True, timeout=90)
    assert result.returncode == int(disabled > 0), result.stderr
    rows = re.findall(r"^(\w{4}) BMS event (\d+): (.+)$", result.stdout, re.M)
    assert len(rows) == len({(code, event) for code, event, _ in rows}) == disabled
    assert f"{count} maps, {disabled} disabled BMS events" in result.stdout
    for _, _, row in rows:
        assert re.fullmatch(r"(trigger|action) \d+( -?\d+){8}|dependency( \d+)+|outcome guard|"
                            r"schedule flags -?\d+ interval -?\d+ delay -?\d+", row), row
    assert count == 28
    print(f"{count} maps, {disabled} disabled events, {blocks} disabled script blocks")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary", type=Path)
    parser.add_argument("game", type=Path, nargs="?")
    args = parser.parse_args()
    with TemporaryDirectory() as tmp:
        check(args.binary.resolve(), Path(tmp), args.game)
