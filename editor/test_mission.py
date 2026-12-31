"""Run with python -B editor/test_mission.py [game directory]."""
from pathlib import Path
import struct
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from editor.mission import Event, Mission, Object, catalog, load
from native.bms import layout
from native.pff import files, missions

GAME = None


def fixture():
    # Include unknown header bytes, asymmetric loadout lengths, unused route
    # slots, an event with private bytes, and a nonempty opaque trailer.
    header = bytearray(621)
    header[:4] = b"BMS\x11"
    header[4:13] = b"Test\0junk"
    struct.pack_into("<5I", header, 164, 0, 0, 2, 0, 1)
    struct.pack_into("<4H", header, 576, 1, 3, 99, 2)
    start, marker = bytearray(176), bytearray(176)
    struct.pack_into("<H6xH", start, 0, 6001, 1)
    struct.pack_into("<H6xH", marker, 0, 6005, 5)
    marker[73] = 3
    marker[170] = 83
    metadata = bytearray(20096)
    struct.pack_into("<3I", metadata, 3 * 136, 1, 1, 1)
    metadata[136 * 4 - 1] = 34
    area = struct.pack("<8i", 1, -12, 40, 0, 3, 0, 0, 1)
    rule = struct.pack("<3I5I4B", 1, 0, 0, 0, 0, 0, 0, 0, 57, 0, 0, 41)
    return bytes(header + start + marker + metadata + area + rule + struct.pack("<I", 1) + bytes(range(36)))


def routes(data, number):
    records = layout(data)[0]
    route = struct.unpack_from("<34I", data, records.stop + number * 136)
    base = records.start + 176 * sum(struct.unpack_from("<2I", data, 164))
    return [struct.unpack_from("<H", data, base + 176 * i + 8)[0] for i in route[2:2 + route[1]]]


class MissionTests(unittest.TestCase):
    def test_exact_and_targeted_edit(self):
        b = fixture()
        m = Mission(b)
        m.title = m.title
        self.assertEqual(m.to_bytes(), b)
        m.update(0, x=-1.25, y=17.5, z=4, heading=-123, stance=2)
        expected = bytearray(b)
        struct.pack_into("<iii", expected, 621 + 16, -81920, 1146880, 262144)
        struct.pack_into("<h", expected, 621 + 52, -123)
        expected[621 + 67] = 2
        self.assertEqual(m.to_bytes(), expected)

    def test_structural_edits(self):
        m = Mission(fixture())
        starts = m.set_starts(4)
        self.assertTrue(m.coop)
        self.assertEqual(len(starts), 4)
        self.assertEqual(len(set(o.id for o in m.objects)), 5)
        self.assertEqual(routes(m.to_bytes(), 3), [5])
        m.set_starts(2)
        self.assertEqual(routes(m.to_bytes(), 3), [5])
        m.set_starts(1)
        self.assertEqual(m.to_bytes(), fixture())
        i = m.duplicate(1)
        ssn = m.objects[i].id
        self.assertEqual(routes(m.to_bytes(), 3), [5, ssn])
        self.assertEqual(m.objects[i].waypoint, 1)
        m.update(i, route=4, waypoint=0)
        self.assertEqual(routes(m.to_bytes(), 4), [ssn])
        m.remove(1)
        self.assertEqual(routes(m.to_bytes(), 4), [ssn])
        self.assertEqual(routes(m.to_bytes(), 3), [])
        self.assertEqual(m.objects[1].raw[170], 83)

    def test_route_overflow_does_not_mutate(self):
        m = Mission(fixture())
        for _ in range(31):
            m.duplicate(1)
        before = m.to_bytes()
        with self.assertRaises(ValueError):
            m.duplicate(1)
        self.assertEqual(m.to_bytes(), before)

    def test_mission_from_template(self):
        source = Mission(fixture(), "hello")
        blank = source.new("Untitled")
        self.assertEqual((len(blank.objects), len(blank.areas), blank.wac), (1, 0, ""))
        self.assertEqual(routes(blank.to_bytes(), 3), [])
        blank.add(source.objects[1], x=10, y=20, z=5)
        blank.add(Object(0, bytes(176)))
        blank.add(Object(3, bytes(176)))
        blank.add(Object(1, bytes(176)))
        self.assertEqual([o.partition for o in blank.objects], [0, 1, 2, 2, 3])
        self.assertEqual(routes(blank.to_bytes(), 3), [blank.objects[3].id])
        self.assertEqual(source.to_bytes(), fixture())

    def test_events_and_areas(self):
        m = Mission(fixture())
        m.events[0].triggers.append([0, 4, 1, 88, 0, -1, -1, 0])
        m.events.append(Event(actions=[[0, 8, 0, -1, -1, -1, -1, 0]], delay=4194304))
        m.areas.append([2, 1, 2, 3, 4, 5, 6, 2])
        b = m.to_bytes()
        self.assertEqual(layout(b)[2], (2, 1, 1))
        self.assertEqual(b[-36:], bytes(range(36)))
        self.assertEqual((Mission(b).events, Mission(b).areas), (m.events, m.areas))
        m.events[0].actions = [[0] * 8] * 256
        with self.assertRaises(ValueError):
            m.to_bytes()

    def test_rejections(self):
        b = fixture()
        for cut in (0, 616, 968, len(b) - 1):
            with self.assertRaises(ValueError):
                Mission(b[:cut])
        invalid = bytearray(b)
        struct.pack_into("<I", invalid, layout(b, True)[0] - 20, 0xffffffff)
        with self.assertRaises(ValueError):
            Mission(invalid)
        m = Mission(b)
        for fields in ({"id": 55}, {"x": 32768}, {"heading": 50000}, {"z": float("nan")},
                       {"group": 128}, {"stance": 0}, {"type": 2}, {"route": -1}):
            with self.assertRaises(ValueError):
                m.update(1, **fields)
        with self.assertRaises(ValueError):
            m.remove(0)
        with self.assertRaises(ValueError):
            m.title = "a" * 32
        self.assertEqual(m.to_bytes(), b)

    def test_loose_io(self):
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp) / "example.bms"
            wac = path.with_suffix(".wac")
            m = Mission(fixture(), "; café\r\n")
            m.save(path)
            self.assertEqual(wac.read_bytes(), b"; caf\xe9\r\n")
            self.assertEqual(load(temp, path).to_bytes(), fixture())
            with self.assertRaises(FileExistsError):
                m.save(path)
            m.wac = "replacement"
            m.save(path, overwrite=True)
            self.assertEqual(load(temp, path).wac, "replacement")
            m.wac = "\x00"
            with self.assertRaises(ValueError):
                m.save(path, overwrite=True)
            self.assertEqual(load(temp, path).wac, "replacement")

    def test_installed_maps(self):
        if GAME is None:
            self.skipTest("Pass the game folder to check installed maps")
        original = dict(missions(GAME))
        scripts = {}
        for archive in ("localres.pff", "EXP1.PFF"):
            with (GAME / archive).open("rb") as stream:
                for name, pos, size in files(GAME / archive):
                    if name.endswith(".wac"):
                        stream.seek(pos)
                        scripts[name] = stream.read(size)
        codes = catalog(GAME)
        self.assertEqual(len(set(codes)), 28)
        with tempfile.TemporaryDirectory() as temp:
            for code in codes:
                with self.subTest(code=code):
                    stem = ("spbhd_" if code.startswith("BH") else "tsbhd_") + code[2:]
                    m = load(GAME, code)
                    path = Path(temp) / (stem + ".bms")
                    m.save(path)
                    self.assertEqual(path.read_bytes(), original[path.name])
                    self.assertEqual(path.with_suffix(".wac").read_bytes(), scripts[stem + ".wac"])
                    self.assertEqual(load(GAME, path).to_bytes(), original[path.name])
                    blank = m.new("New mission")
                    self.assertEqual(len(layout(blank.to_bytes())[1]), 1)
                    starts = m.set_starts(4)
                    self.assertEqual(len(layout(m.to_bytes())[1]), 4)
                    m.set_starts(1)
                    self.assertEqual(m.to_bytes(), original[path.name])
                    if code == "BH02":
                        self.assertEqual(routes(m.to_bytes(), 67)[-2:], [1439, 1447])


if __name__ == "__main__":
    if len(sys.argv) > 1 and not sys.argv[1].startswith("-"):
        GAME = Path(sys.argv.pop(1))
    unittest.main()
