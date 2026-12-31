"""Lossless BMS v17 editing. Positions are metres, headings are degrees.

Object identity is the row, not the SSN. A few stock missions reuse SSNs.
Events and areas use signed editor words with coordinates in 16.16.
"""
from dataclasses import dataclass, field
from pathlib import Path
import math
import re
import struct
import tempfile

from native.pff import files

STRIDE = 176
START = 6001
WAYPOINT = 6005
MARKERS = 2
ROUTE_BYTES = 136
METADATA = 20096
LIMIT = 64 * 1024 * 1024
TIME_UNIT = 64 * 65536


def _integer(value, low, high, name):
    if type(value) not in (int, float) or not low <= value <= high or int(value) != value:
        raise ValueError(f"{name} must be an integer in {low}..{high}")
    return int(value)


def _fixed(value, name):
    if type(value) not in (int, float) or not -32768 <= value < 32768:
        raise ValueError(f"Invalid {name} position")
    return _integer(round(value * 65536), -2147483648, 2147483647, name)


def _text(data, offset, size):
    return data[offset:offset + size].split(b"\0", 1)[0].decode("latin1")


def _name(offset, size):
    def get(m):
        return _text(m._header, offset, size)

    def set_value(m, value):
        if not isinstance(value, str) or "\0" in value or len(value.encode("latin1")) >= size:
            raise ValueError(f"Use at most {size - 1} Latin-1 characters without NUL")
        if get(m) != value:
            m._header[offset:offset + size] = value.encode("latin1").ljust(size, b"\0")

    return property(get, set_value)


# Offset and format in the shared 176-byte object record.
_FIELDS = {
    "type": (0, "H"), "id": (8, "H"), "attributes": (12, "I"),
    "x": (16, "i"), "y": (20, "i"), "z": (24, "i"),
    "waypointDistance": (28, "H"), "heading": (52, "h"), "fov": (56, "H"),
    "alert": (66, "B"), "team": (67, "B"), "stance": (67, "B"),
    "removeIfMore": (68, "B"), "removeIfLess": (69, "B"), "group": (72, "B"),
    "route": (73, "B"), "waypoint": (74, "B"), "advancement": (152, "h"),
    "attackDistance": (156, "H"),
}
_RANGES = {"B": (0, 255), "H": (0, 65535), "h": (-32768, 32767), "I": (0, 4294967295)}


@dataclass(frozen=True, eq=False)
class Object:
    partition: int
    raw: bytes

    def __post_init__(self):
        if self.partition not in range(4) or not isinstance(self.raw, bytes) or len(self.raw) != STRIDE:
            raise ValueError("Invalid BMS object template")

    @property
    def model(self):
        return _text(self.raw, 109, 8)

    def __getattr__(self, name):
        if name not in _FIELDS:
            raise AttributeError(name)
        offset, fmt = _FIELDS[name]
        value = struct.unpack_from("<" + fmt, self.raw, offset)[0]
        return value / 65536 if fmt == "i" else value

    def edited(self, **fields):
        data = bytearray(self.raw)
        for key, value in fields.items():
            if key not in _FIELDS or key in ("type", "id"):
                raise ValueError(f"Cannot edit {key}")
            if key in ("team", "stance") and (key == "stance") != (self.type == START):
                raise ValueError("Player starts store stance in place of team")
            offset, fmt = _FIELDS[key]
            if fmt == "i":
                value = _fixed(value, key)
            else:
                if key == "heading" and isinstance(value, float) and math.isfinite(value):
                    value = round(value)
                value = _integer(value, *_RANGES[fmt], key)
                if key in ("group", "route") and value >= 128:
                    raise ValueError(f"{key} exceeds the 128-entry table")
            struct.pack_into("<" + fmt, data, offset, value)
        return Object(self.partition, bytes(data))


@dataclass
class Event:
    triggers: list = field(default_factory=list)
    actions: list = field(default_factory=list)
    flags: int = 0
    interval: int = 0
    delay: int = 0
    _unknown: tuple = (0, 0)


def _records(rows):
    data = bytearray()
    for row in rows:
        if len(row) != 8:
            raise ValueError("Expected eight signed words per record")
        data.extend(struct.pack("<8i", *(_integer(x, -2147483648, 2147483647, "word") for x in row)))
    return data


def _read_events(data, offset, count):
    if offset + 12 > len(data):
        raise ValueError("Missing BMS event index")
    n, nt, na = struct.unpack_from("<3I", data, offset)
    table = offset + 12
    base = table + 24 * n
    tail = base + 32 * (nt + na)
    if n != count or tail + 4 > len(data) or len(data) != tail + 4 + 36 * struct.unpack_from("<I", data, tail)[0]:
        raise ValueError("Inconsistent BMS event counts or trailer")

    def rows(first, size):
        return [list(struct.unpack_from("<8i", data, base + j * 32)) for j in range(first, first + size)]

    events = []
    t = a = 0
    for i in range(n):
        flags, ti, ai, interval, delay, u, tc, ac, v = struct.unpack_from("<5I4B", data, table + i * 24)
        if ti != t or ai != a or ti + tc > nt or ai + ac > na:
            raise ValueError(f"Invalid event offsets at {i}")
        events.append(Event(rows(t, tc), rows(nt + a, ac), flags, interval, delay, (u, v)))
        t += tc
        a += ac
    if (t, a) != (nt, na):
        raise ValueError("Unclaimed event records")
    return events, data[tail:]


def _write_events(events):
    table, tests, effects = bytearray(), bytearray(), bytearray()
    for event in events:
        u, v = event._unknown
        tc, ac = len(event.triggers), len(event.actions)
        if max(tc, ac) > 255:
            raise ValueError("A rule may contain up to 255 triggers and 255 actions")
        flags, interval, delay = (_integer(x, 0, 4294967295, "event field")
                                  for x in (event.flags, event.interval, event.delay))
        table.extend(struct.pack("<5I4B", flags, len(tests) // 32, len(effects) // 32,
                                 interval, delay, u, tc, ac, v))
        tests.extend(_records(event.triggers))
        effects.extend(_records(event.actions))
    return struct.pack("<3I", len(events), len(tests) // 32, len(effects) // 32) + table + tests + effects


def _markers(objects):
    return [o for o in objects if o.partition == MARKERS]


def _route_table(metadata, objects):
    # The index is relative to the marker partition. Keep the authored
    # order for ties, including the repeated final 7 on BH02 route 67.
    routes = [[] for _ in range(128)]
    for i, obj in enumerate(_markers(objects)):
        if obj.type == WAYPOINT and obj.route:
            if obj.route >= len(routes):
                raise ValueError("Waypoint route exceeds 127")
            routes[obj.route].append((obj.waypoint, i))
    result = bytearray(metadata)
    for route, pairs in enumerate(routes):
        if len(pairs) > 32:
            raise ValueError(f"Route {route} already has 32 waypoints")
        pos = route * ROUTE_BYTES
        _, old_count, *old = struct.unpack_from("<34I", result, pos)
        if old_count > 32:
            raise ValueError("Invalid waypoint count")
        indices = [index for _, index in sorted(pairs)]
        if old[:old_count] != indices:
            struct.pack_into("<I", result, pos + 4, len(indices))
            for slot in range(max(len(indices), old_count)):
                value = indices[slot] if slot < len(indices) else 0
                struct.pack_into("<I", result, pos + 8 + 4 * slot, value)
    return result


class Mission:
    title = _name(4, 32)
    terrain = _name(68, 16)
    environment = _name(220, 16)

    def __init__(self, data, wac=""):
        if not 616 <= len(data) <= LIMIT or data[:4] != b"BMS\x11":
            raise ValueError("Expected BMS v17")
        counts = struct.unpack_from("<4I", data, 164)
        event_count, = struct.unpack_from("<I", data, 180)
        area_count, issued, _, choices = struct.unpack_from("<4H", data, 576)
        first = 616 + issued + choices
        end = first + STRIDE * sum(counts)
        start = end + METADATA
        offset = start + 32 * area_count
        if offset + 12 > len(data):
            raise ValueError("Truncated objects or areas")
        self._header = bytearray(data[:first])
        self._metadata = bytearray(data[end:start])
        self.objects = []
        p = first
        for partition, count in enumerate(counts):
            for _ in range(count):
                self.objects.append(Object(partition, bytes(data[p:p + STRIDE])))
                p += STRIDE
        self.areas = [list(row) for row in struct.iter_unpack("<8i", data[start:offset])]
        self.events, self._trailer = _read_events(data, offset, event_count)
        self.wac = wac

    @property
    def save_limit(self):
        return self._header[555]

    @save_limit.setter
    def save_limit(self, value):
        self._header[555] = _integer(value, 0, 9, "save limit")

    @property
    def coop(self):
        return self._header[139] == 1

    @coop.setter
    def coop(self, value):
        if not isinstance(value, bool):
            raise ValueError("Expected a boolean co-op setting")
        self._header[139] = int(value)

    def _index(self, index):
        if type(index) is not int or not 0 <= index < len(self.objects):
            raise ValueError("Unknown object index")
        return index

    def _replace(self, objects):
        metadata = _route_table(self._metadata, objects)
        self.objects = objects
        self._metadata = metadata

    def update(self, index, **fields):
        obj = self.objects[self._index(index)]
        replacement = obj.edited(**fields)
        if obj.type == WAYPOINT and ("route" in fields or "waypoint" in fields):
            objects = self.objects.copy()
            objects[index] = replacement
            self._replace(objects)
        else:
            self.objects[index] = replacement

    def _unused_id(self):
        used = {obj.id for obj in self.objects}
        for i in range(9999, 0, -1):
            if i not in used:
                return i
        raise ValueError("No free mission serial numbers")

    def add(self, template, **fields):
        if not isinstance(template, Object):
            raise ValueError("Expected an object template")
        if template.type == START:
            count = sum(o.type == START for o in self.objects)
            if count >= (4 if self.coop else 1):
                raise ValueError("Use set_starts to change the player count")
        fields = dict(fields)
        if template.type == WAYPOINT and "waypoint" not in fields:
            route = fields.get("route", template.route)
            points = [o.waypoint for o in self.objects if o.type == WAYPOINT and o.route == route]
            fields["waypoint"] = max(points, default=-1) + 1
        raw = bytearray(template.edited(**fields).raw)
        struct.pack_into("<H", raw, 8, self._unused_id())
        obj = Object(template.partition, bytes(raw))
        index = next((i for i, o in enumerate(self.objects) if o.partition > obj.partition),
                     len(self.objects))
        objects = self.objects.copy()
        objects.insert(index, obj)
        self._replace(objects)
        return index

    def duplicate(self, index, **fields):
        return self.add(self.objects[self._index(index)], **fields)

    def remove(self, index):
        obj = self.objects[self._index(index)]
        if obj.type == START and sum(o.type == START for o in self.objects) == 1:
            raise ValueError("Cannot delete the last player start")
        self._replace(self.objects[:index] + self.objects[index + 1:])

    def set_starts(self, count, spacing=1.5):
        """Keep existing slots, then add missing ones in local ground coordinates."""
        count = _integer(count, 1, 4, "players")
        if type(spacing) not in (int, float) or not 0 < spacing <= 100:
            raise ValueError("Spacing must be between zero and 100 metres")
        starts = [o for o in self.objects if o.type == START]
        if not starts:
            raise ValueError("Missing player start")
        first = starts[0]
        angle = math.radians(first.heading)
        c, s = math.cos(angle), math.sin(angle)
        objects = [o for o in self.objects if o not in starts[count:]]
        used = {o.id for o in objects}
        ids = (i for i in range(9999, 0, -1) if i not in used)
        index = objects.index(starts[min(count, len(starts)) - 1]) + 1
        for side, forward in [(-1, 0), (1, 0), (0, -1)][len(starts) - 1:count - 1]:
            x = first.x + spacing * (side * c + forward * s)
            y = first.y + spacing * (forward * c - side * s)
            raw = bytearray(first.edited(x=x, y=y).raw)
            identifier = next(ids, None)
            if identifier is None:
                raise ValueError("No free mission serial numbers")
            struct.pack_into("<H", raw, 8, identifier)
            objects.insert(index, Object(first.partition, bytes(raw)))
            index += 1
        self._replace(objects)
        self.coop = count > 1
        return [i for i, obj in enumerate(objects) if obj.type == START]

    def new(self, title):
        """Start a blank mission with the source terrain, loadout and one spawn."""
        result = Mission(self.to_bytes())
        result.title = title
        result.set_starts(1)
        result.objects = [o for o in result.objects if o.type == START]
        result._metadata[:128 * ROUTE_BYTES] = bytes(128 * ROUTE_BYTES)
        result.events = [Event()]
        result.areas = []
        result._trailer = bytes(4)
        return result

    def to_bytes(self):
        header = self._header.copy()
        counts = [0] * 4
        previous = 0
        for o in self.objects:
            if o.partition < previous:
                raise ValueError("Objects must remain in partition order")
            previous = o.partition
            counts[previous] += 1
        struct.pack_into("<5I", header, 164, *counts, len(self.events))
        struct.pack_into("<H", header, 576, _integer(len(self.areas), 0, 255, "area count"))
        objects = b"".join(o.raw for o in self.objects)
        result = bytes(header) + objects + self._metadata + _records(self.areas)
        result += _write_events(self.events) + self._trailer
        if len(result) > LIMIT:
            raise ValueError("Mission too large")
        return result

    def save(self, path, overwrite=False):
        path = Path(path)
        if path.suffix.lower() != ".bms":
            raise ValueError("Use a .bms filename")
        if not isinstance(self.wac, str) or "\x00" in self.wac:
            raise ValueError("Expected a text WAC script")
        _save_pair(path, self.to_bytes(), self.wac.encode("latin1"), overwrite)


def _sidecar(path):
    candidates = [f for f in path.parent.iterdir() if f.name.lower() == path.stem.lower() + ".wac"]
    if len(candidates) > 1:
        raise ValueError("Ambiguous WAC filenames")
    return candidates[0] if candidates else path.with_suffix(".wac")


def _save_pair(path, data, script, overwrite):
    # Stage both payloads before touching either destination. Reserve new
    # names exclusively. Roll back the sidecar if replacing the BMS fails.
    wac = _sidecar(path)
    destinations = [(wac, script), (path, data)]
    pending = []
    created = []
    original = None
    for target, contents in destinations:
        if len(contents) > LIMIT:
            raise ValueError("File too large")
        if target.is_symlink() or (target.exists() and (not overwrite or not target.is_file())):
            raise FileExistsError(target)
    try:
        for target, contents in destinations:
            with tempfile.NamedTemporaryFile(dir=target.parent, delete=False) as stream:
                pending.append(Path(stream.name))
                stream.write(contents)
        for target, _ in destinations:
            if overwrite and target.exists():
                if target == wac:
                    original = _loose(target)
            else:
                with target.open("xb"):
                    created.append(target)
        pending[0].replace(wac)
        try:
            pending[1].replace(path)
        except OSError:
            if original is not None:
                with tempfile.NamedTemporaryFile(dir=wac.parent, delete=False) as stream:
                    pending.append(Path(stream.name))
                    stream.write(original)
                pending[-1].replace(wac)
            raise
    except OSError:
        for target in created:
            target.unlink(missing_ok=True)
        raise
    finally:
        for filename in pending:
            filename.unlink(missing_ok=True)


def _loose(path):
    with path.open("rb") as f:
        data = f.read(LIMIT + 1)
    if len(data) > LIMIT:
        raise ValueError("File too large")
    return data


def _archives(root):
    root = Path(root)
    for code, filename, prefix in (("BH", "localres.pff", "spbhd_"), ("TS", "EXP1.PFF", "tsbhd_")):
        path = root / filename
        if not path.is_file():
            path = next((p for p in root.iterdir() if p.name.lower() == filename.lower()), None)
        if path is not None:
            yield code, path, prefix


def catalog(root):
    result = []
    for code, path, prefix in _archives(root):
        for key, _, _ in files(path):
            if re.fullmatch(prefix + r"[0-9]{2}\.bms", key):
                result.append(code + key[6:8])
    return sorted(result)


def load(root, code_or_bms_path):
    code = str(code_or_bms_path).upper()
    if not re.fullmatch(r"(BH|TS)[0-9]{2}", code):
        path = Path(code_or_bms_path)
        if path.suffix.lower() != ".bms":
            raise ValueError("Expected a campaign code or a .bms file")
        script = _sidecar(path)
        return Mission(_loose(path), _loose(script).decode("latin1") if script.exists() else "")
    for campaign, path, prefix in _archives(root):
        if code[:2] != campaign:
            continue
        stem = prefix + code[2:]
        members = {}
        with path.open("rb") as stream:
            for key, offset, length in files(path):
                if key in (stem + ".bms", stem + ".wac"):
                    if length > LIMIT or key in members:
                        raise ValueError(f"Invalid archive member {key}")
                    stream.seek(offset)
                    members[key] = stream.read(length)
                    if len(members[key]) != length:
                        raise ValueError(f"Truncated archive member {key}")
        if stem + ".bms" in members:
            return Mission(members[stem + ".bms"], members.get(stem + ".wac", b"").decode("latin1"))
    raise ValueError(f"Campaign mission {code} was not found")
