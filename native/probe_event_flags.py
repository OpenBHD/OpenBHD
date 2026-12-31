"""Build a loose BH00 trigger probe or inspect the resulting retail F5 save.

Use an isolated 1.4.0.20 installation with the output files in its root.
Start Weapons Range South in Instant Action and save without moving after
five seconds. Inspect the resulting 0spbhd_001.bmx. Events 1 to 4 encode
FF, FT, TF, TT. Events 5 to 8 check OR, inversion and an untreated true
condition. Events 11 and 12 depend on the two unusual actions in 9 and 10.
Use --delayed for the second experiment. Save before ten seconds, then
again after forty seconds. Supply --delayed when inspecting those saves.
"""
import argparse
from pathlib import Path
import struct

from bms import layout
from pff import files


def condition(flag, value):
    # Untouched variable 88 equals zero.
    return flag, 4, 1, 88, int(not value), -1, -1, 0


def listener(event):
    return 0, 3, 0, event, -1, -1, -1, 0


DIALOGUE = (0, 7, 0, 0, 0, -1, -1, 0)
CLEAR = (0, 1, 0, 57, 0, -1, -1, 0)
MARK = (0, 35, 0, 1, 1, -1, -1, 0)
RULES = [
    ([], MARK),
    *[([condition(3, a), condition(0, b)], MARK)
      for a in (False, True) for b in (False, True)],
    ([condition(2, False), condition(0, True)], MARK),
    ([condition(1, True)], MARK),
    ([condition(1, False)], MARK),
    ([condition(0, True)], MARK),
    ([], DIALOGUE),
    ([], CLEAR),
    ([listener(9)], MARK),
    ([listener(10)], MARK),
    ([], MARK),
]


def build(data, delayed=False):
    records, _, counts = layout(data)
    if counts != (21, 15, 41) or any(data[i + 72] == 57 for i in records):
        raise ValueError("Expected original BH00 with absent group 57")
    base, nt = layout(data, True)
    table = base - 24 * counts[0]
    result = bytearray(data)
    trigger = action = 0
    for i in range(counts[0]):
        tests, effect = RULES[i] if i < len(RULES) else ([], MARK)
        # Preserve the original table lengths and give event zero all surplus actions.
        count = counts[2] - counts[0] + 1 if not i else 1
        struct.pack_into("<5I4B", result, table + i * 24, 0, trigger, action, 0, 0, 0, len(tests), count, 0)
        for test in tests:
            struct.pack_into("<8i", result, base + 32 * trigger, *test)
            trigger += 1
        for _ in range(count):
            struct.pack_into("<8i", result, base + 32 * (nt + action), *effect)
            action += 1
    if (trigger, action) != counts[1:]:
        raise ValueError("Probe table length mismatch")
    if delayed:
        result[555] = 2
        for i in (9, 19):
            struct.pack_into("<I", result, table + i * 24 + 16, 30 * 64 * 65536)
        # Move the final action to the preceding rule, leaving a blank row.
        result[table + 19 * 24 + 22] = 2
        result[table + 20 * 24 + 22] = 0
        struct.pack_into("<I", result, table + 20 * 24 + 8, action)
    return result


def inspect(path, delayed=False):
    data = path.read_bytes()
    if data[4:20].lower() != b"701bspbhd_00.bms":
        raise ValueError("Expected BH00 retail save")
    base, count, stride = struct.unpack_from("<III", data, 520)
    if (count, stride) != (21, 24) or base + count * stride > len(data):
        raise ValueError("Unexpected event table")
    actions, na, size = struct.unpack_from("<III", data, 552)
    if (na, size) != (41, 32) or actions + na * size > len(data):
        raise ValueError("Unexpected action table")
    for i, (tests, effect) in enumerate(RULES):
        if data[base + i * stride + 21] != len(tests):
            raise ValueError(f"Unexpected trigger count in event {i}")
        if struct.unpack_from("<8i", data, actions + (20 + i) * size) != effect:
            raise ValueError(f"Unexpected action in event {i}")
    ticks, = struct.unpack_from("<I", data, 80)
    states = [data[base + i * stride + 20] for i in range(count)]
    print("Ticks", ticks, "event flags", *states)
    expected = [1] * count
    expected[3] = expected[6] = 0
    if data[base + 20 * stride + 22] != int(not delayed):
        raise ValueError("Wrong probe variant")
    if delayed:
        if ticks < 620:
            expected[11] = 0
        elif ticks < 2480:
            raise ValueError("Save before ten seconds or after forty seconds")
    if states != expected:
        raise ValueError("Different latches from the 1.4.0.20 reference")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path, help="game folder to generate, or BMX file to inspect")
    parser.add_argument("output", nargs="?", type=Path, help="new folder for disposable mission files")
    parser.add_argument("--delayed", action="store_true", help="delay events 9 and 19 and leave event 20 blank")
    args = parser.parse_args()
    if args.output:
        archive = args.source / "localres.pff"
        args.output.mkdir()
        with archive.open("rb") as f:
            for name, offset, length in files(archive):
                if name.startswith("spbhd_00."):
                    f.seek(offset)
                    data = f.read(length)
                    (args.output / name).write_bytes(build(data, args.delayed) if name.endswith(".bms") else data)
    else:
        inspect(args.source, args.delayed)
