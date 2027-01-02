"""Run with python3 -B native/probe_damage_tests.py. No game files required."""
import struct
import unittest

from probe_damage import inspect, records


def save():
    player = 1064 + 1460 + 3656
    events = player + 1460
    triggers = events + 102 * 24
    data = bytearray(triggers + 101 * 32)
    struct.pack_into("<I16s", data, 0, 1064, b"701BSPBHD_00.bms")
    struct.pack_into("<I", data, 80, 123)
    struct.pack_into("<3I", data, 248, 1064, 1, 1460)
    for offset in (216, 232):
        struct.pack_into("<3I", data, offset, 2524, 0, 1460)
    struct.pack_into("<3I", data, 264, 2524, 1, 3656)
    struct.pack_into("<7I", data, 520, events, 102, 24, 0, triggers, 101, 32)
    for at, ssn, hp in ((1064, 20, -11), (player, 10000, 85)):
        struct.pack_into("<I", data, at + 36, ssn)
        struct.pack_into("<h", data, at + 100, hp)
    for i, record in enumerate(records()):
        struct.pack_into("<8i", data, triggers + i * 32, *record)
    for i in range(53):
        data[events + i * 24 + 20] = 1
    return data


class DamageProbe(unittest.TestCase):
    def test_signed_health(self):
        data = save()
        self.assertEqual(inspect(data), (123, 85, -11, 1, 51))
        for offset in (524, 540):
            struct.pack_into("<I", data, offset, 0)
        self.assertEqual(inspect(data, incoming=True), (123, 85, -11, None, None))

    def test_reject_invalid_save(self):
        for size in (0, 1063, 2523, 7610, len(save()) - 1):
            self.assertRaises(ValueError, inspect, save()[:size])
        for offset in (248, 252, 256, 264, 520, 524, 536, 540, 1064 + 36):
            data = save()
            struct.pack_into("<I", data, offset, 0xffffffff)
            self.assertRaises(ValueError, inspect, data)
        data = save()
        events, = struct.unpack_from("<I", data, 520)
        data[events + 3 * 24 + 20] = 0
        self.assertRaises(ValueError, inspect, data)


if __name__ == "__main__":
    unittest.main()
