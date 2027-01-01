"""One editor document shared by the browser and optional stdio client."""
import json
import base64
import struct
import ipaddress
import os
import re
import subprocess
import tempfile
import threading
from collections import Counter
from pathlib import Path

if __package__:
    from . import mission, extensions, studio, scene_edit, mods
else:
    import mission, extensions, studio, scene_edit, mods

HERE = Path(__file__).resolve().parent
DIST = HERE.parent / "dist"
FIELDS = "id type x y z heading group team stance route waypoint alert fov attackDistance waypointDistance advancement attributes removeIfMore removeIfLess partition model".split()
PLACES = {6001: "Player start", 6005: "Waypoint", 6088: "Effect target"}
RECORDS = ("flags", "interval", "delay", "triggers", "actions")


def item_names():
    names = {}
    for path in (HERE.parent / "native/items.inc", HERE.parent / "native/actors.hpp"):
        for key, name in re.findall(r'\{(\d+),\s*"([a-zA-Z0-9_]+)"\}', path.read_text()):
            names[int(key)] = name
    return {**names, **PLACES}


def describe(obj, names):
    data = {k: getattr(obj, k) for k in FIELDS}
    data['name'] = names.get(obj.type) or obj.model or f"Item {obj.type}"
    if obj.type == 6088:
        data["effect"] = obj.raw[117:149].split(b"\0")[0].decode("latin1")
    if obj.type == 6005:
        data["label"] = struct.unpack_from("<i", obj.raw, 88)[0]
    return data


def stem(name):
    if not re.fullmatch(r"[A-Za-z0-9_-]{1,48}", name) or re.fullmatch(
            r"CON|PRN|AUX|NUL|COM[0-9]|LPT[0-9]", name.upper()):
        raise ValueError("Use a short file name with letters, numbers, hyphens or underscores")
    return name


def safe_index(items, i):
    if type(i) is not int or not 0 <= i < len(items):
        raise ValueError("Index outside the document")
    return items[i]


def record(event):
    return {key: getattr(event, key) for key in RECORDS}


class Project:
    def __init__(self, root, workspace, code, client, mcp):
        self.lock = threading.RLock()
        self.root = root.resolve()
        self.workspace = workspace.resolve()
        self.workspace.mkdir(parents=True, exist_ok=True)
        self.client, self.mcp = client, mcp
        self.revision, self.scene, self.serial = 0, 0, 0
        self.clipboard_id = 0
        self.undo, self.redo = [], []
        self.templates, self.names = {}, item_names()
        self.codes = mission.catalog(self.root)
        self.titles = {code: mission.load(self.root, code).title for code in self.codes}
        self.launches = []
        self.open(code)

    def open(self, code, name="", blank="", imported=None):
        if code not in self.codes:
            raise ValueError("Unknown base mission")
        base = mission.load(self.root, code)
        if name:
            path = self.workspace / stem(name)
            if path.is_symlink() or any(p.is_symlink() for p in path.iterdir()):
                raise ValueError("Unsupported project link")
            document = mission.load(self.root, path / "mission.bms")
        elif blank:
            document = base.new(blank)
        elif imported:
            document = imported
        else:
            document = base
        if not 1 <= sum(o.type == 6001 for o in document.objects) <= 4:
            raise ValueError("A mission requires one to four player starts")
        if len(document.wac.encode()) > 1048576 or chr(0) in document.wac:
            raise ValueError("WAC must contain at most 1 MiB of text without NUL")
        if document.terrain.lower() != base.terrain.lower():
            raise ValueError("Choose a base mission with the same terrain as the imported file")
        compounds, mod = mods.read(path if name else None)
        tracks, assets = studio.read(path if name else None)
        self.land, self.cinema, self.voices = extensions.read(path / 'mission.bms' if name else None)
        self.animations, self.assets = tracks, assets
        self.compounds, self.mod = compounds, mod
        self.code, self.name, self.m = code, name, document
        self.clipboard = ()
        self.undo.clear()
        self.redo.clear()
        self.saved = None if blank or imported else self.snapshot()
        self.revision += 1
        self.scene += 1
        self.selected = next((i for i, o in enumerate(document.objects) if o.type == 6001), 0)
        self.base_types = {o.type for o in base.objects}
        self.dirty = self.saved is None

    def snapshot(self):
        return self.m.to_bytes(), self.m.wac, self.land, self.cinema, self.voices, self.animations, self.assets, self.compounds, self.mod

    def restore(self, snapshot):
        bms, script, self.land, self.cinema, self.voices, self.animations, self.assets, self.compounds, self.mod = snapshot
        self.m = mission.Mission(bms, script)

    def write(self, path, overwrite=False, project=False):
        if project:
            extra = mods.metadata(self)
        else:
            _, models = mods.compile_models(self)
            extra = {".models": models} if models or overwrite and path.with_suffix(".models").exists() else {}
        extensions.write(path, self.m, self.land, self.cinema, self.voices, overwrite,
                         studio.encode(self.animations, self.assets) if project else None, extra)


    def library(self):
        if not self.templates:
            for code in self.codes:
                for obj in mission.load(self.root, code).objects:
                    if obj.type != 6001:
                        self.templates.setdefault(obj.type, obj)
        return [describe(o, self.names) for o in self.templates.values()]

    def status(self):
        return dict(code=self.code, name=self.name, title=self.m.title,
                    revision=self.revision, dirty=self.dirty, scene=self.scene,
                    undo=bool(self.undo), redo=bool(self.redo), selected=self.selected, mcp=self.mcp)

    def inspect(self):
        m = self.m
        return dict(**self.status(), terrain=m.terrain, environment=m.environment,
                    fog=struct.unpack_from("<H",m._header,158)[0], reverse=bool(m._header[136]&32),
                    zoom=struct.unpack_from("<f",m._header,572)[0],
                    saveLimit=m.save_limit, coop=m.coop, starts=sum(o.type == 6001 for o in m.objects),
                    objectCount=len(m.objects), areaCount=len(m.areas), eventCount=len(m.events),
                    scriptLines=len(m.wac.splitlines()))

    def state(self):
        m = self.m
        return dict(**self.inspect(), codes=self.codes, titles=self.titles, objects=[describe(o, self.names) for o in m.objects],
                    events=[record(e) for e in m.events], areas=m.areas, script=m.wac,
                    land=base64.b64encode(self.land).decode(), waterLevel=struct.unpack_from("<i",m._header,152)[0],
                    cinematics=extensions.decode(self.cinema), voices=sorted(self.voices),
                    compounds=sorted(self.compounds), mod=json.loads(self.mod),
                    animations=sorted(self.animations), assets=studio.catalog(self)["assets"],
                    projects=sorted(p.parent.name for p in self.workspace.glob("*/project.json")
                                    if not p.parent.is_symlink() and not p.is_symlink()))

    def find(self, ssn):
        hits = [i for i, o in enumerate(self.m.objects) if o.id == ssn]
        if len(hits) != 1:
            raise ValueError("SSN missing or ambiguous")
        return hits[0]

    def save(self, name, replace=False):
        folder = self.workspace / stem(name)
        if folder.exists():
            if not replace or name != self.name or folder.is_symlink():
                raise ValueError("That name is already in use. Save a new copy.")
            if any(p.is_symlink() for p in folder.iterdir()):
                raise ValueError("Project contains links")
            disk = mission.load(self.root, folder / "mission.bms")
            if (disk.to_bytes(), disk.wac, *extensions.read(folder / "mission.bms"), *studio.read(folder), *mods.read(folder)) != self.saved:
                raise ValueError("Project changed on disk. Choose a different name to save a copy.")
            self.write(folder / "mission.bms", overwrite=True, project=True)
        else:
            with tempfile.TemporaryDirectory(dir=self.workspace) as tmp:
                project = Path(tmp) / "project"
                project.mkdir()
                self.write(project / "mission.bms", project=True)
                (project / "project.json").write_text(json.dumps(dict(base=self.code, version=1)))
                project.rename(folder)
        self.saved, self.dirty, self.name = self.snapshot(), False, name
        self.revision += 1
        return dict(name=name, file=f"{name}/mission.bms", revision=self.revision)

    def copy_selection(self, indices):
        # Objects are immutable. Retain the complete records even after a delete or undo.
        if not isinstance(indices, list) or not 1 <= len(indices) <= scene_edit.MAX:
            raise ValueError("Select 1 to 256 objects")
        objects = tuple(safe_index(self.m.objects, i) for i in indices)
        if len(set(indices)) != len(indices):
            raise ValueError("Repeated selection")
        if len(objects) > 1 and any(o.partition == 2 for o in objects):
            raise ValueError("Copy markers one at a time")
        self.clipboard = objects
        self.clipboard_id += 1
        return dict(id=self.clipboard_id, count=len(objects))

    def edit(self, op, a):
        m = self.m
        index = a.get("index", self.selected)
        if op == "scene_edit":
            index = scene_edit.edit(self, a)
        elif op == "mod_set":
            self.mod = mods.manifest(a)
        elif op == "animation_save":
            name = studio.check_name(a["name"])
            self.animations = studio.update(self.animations, name, studio.encode_track(a["track"]), 8)
        elif op == "asset_add":
            name = studio.check_name(a["name"], True)
            if name in self.assets:
                raise ValueError("Choose a new asset name")
            self.assets = studio.update(self.assets, name, studio.decode_asset(name, a["data"]), 64)
        elif op == "asset_remove":
            name = studio.check_name(a["name"], True)
            if name not in self.assets:
                raise ValueError("Unknown asset")
            self.assets = {k: v for k, v in self.assets.items() if k != name}
        elif op == "terrain":
            self.land = extensions.edit(self.land, a)
            if "water" in a:
                # BMS uses half metres. Zero means use the TRN's water height.
                level = a["water"]
                if level >= 0:
                    struct.pack_into("<i", m._header, 152, min(511, round(level / 128)))
                elif "baseLevel" in a:
                    struct.pack_into("<i", m._header, 152, extensions.integer(a["baseLevel"],0,511))
        elif op == "cinematics":
            self.cinema = extensions.encode(a, self.voices)
            if any(c["event"] >= len(m.events) for c in a["cues"]):
                raise ValueError("Choose an existing event for each voice cue")
        elif op == "voice":
            name, data = a["name"], base64.b64decode(a["data"], validate=True)
            extensions.voice(name, data)
            if name.lower() in {s.lower() for s in self.voices}:
                raise ValueError("Use a different voice filename")
            if sum(map(len, self.voices.values())) + len(data) > 64*1024**2 or len(self.voices)>=256:
                raise ValueError("Project voice limit reached")
            self.voices = {**self.voices, name: data}
        elif op == "object_update":
            index = self.find(a['ssn'])
            m.update(index, **{k: v for k, v in a.items() if k != "ssn"})
        elif op == "edit":
            safe_index(m.objects, index)
            m.update(index, **a['fields'])
        elif op == "paste":
            if not self.clipboard or a.get("id") != self.clipboard_id:
                raise ValueError("Clipboard changed. Copy the selection again.")
            index = scene_edit.paste(m, self.clipboard, a)
        elif op == "duplicate":
            safe_index(m.objects, index)
            index = m.duplicate(index, **a.get("fields", {}))
        elif op == "remove":
            safe_index(m.objects, index)
            m.remove(index)
            index = min(index, len(m.objects)-1)
        elif op == "place":
            if not self.templates:
                self.library()
            if a["type"] not in self.templates:
                raise ValueError("Unknown item type. Search the installed library first.")
            index = m.add(self.templates[a["type"]], **a["fields"])
        elif op == "marker":
            fields = dict(a["fields"])
            kind = a["kind"]
            if kind == "spawn":
                starts = [i for i, obj in enumerate(m.objects) if obj.type == 6001]
                slot = extensions.integer(a["slot"], 1, min(4, len(starts)+1))
                if slot > len(starts):
                    starts = m.set_starts(slot)
                index = starts[slot-1]
                m.update(index, **fields)
            else:
                if not self.templates:
                    self.library()
                if kind == "waypoint":
                    route = extensions.integer(a["route"], 1, 124)
                    fields.update(route=route, waypointDistance=extensions.integer(a["radius"], 1, 65535))
                    index = m.add(self.templates[6005], **fields)
                    struct.pack_into("<I", m._metadata, route*136, 0 if a["loop"] else 1)
                elif kind == "destination":
                    target = extensions.integer(a["number"], 1, 255)
                    if any(o.type == 6088 and o.waypoint == target for o in m.objects):
                        raise ValueError("Destination number already in use")
                    index = m.add(self.templates[6088], waypoint=target, **fields)
                    raw = bytearray(m.objects[index].raw)
                    name = a["effect"].encode("latin1")
                    if len(name)>31 or b"\0" in name:
                        raise ValueError("Effect names fit 31 characters")
                    raw[117:149] = name.ljust(32, b"\0")
                    m.objects[index] = mission.Object(2, bytes(raw))
                else:
                    raise ValueError("Unknown marker")
        elif op == "replace":
            old = safe_index(m.objects, index)
            template = self.templates[a["type"]]
            if old.partition == 2 or old.partition != template.partition:
                raise ValueError("Choose a replacement of the same category")
            raw = bytearray(old.raw)
            struct.pack_into("<H",raw,0,template.type)
            raw[109:117] = template.raw[109:117]
            m.objects[index] = mission.Object(old.partition,bytes(raw))
        elif op == "settings":
            if "fog" in a:
                struct.pack_into("<H", m._header, 158, extensions.integer(a["fog"], 0, 65535))
                extensions.number(a["zoom"], 0, .99999)
                struct.pack_into("<f", m._header, 572, a["zoom"])
                m._header[136] = (m._header[136] & ~32) | (32 if a["reverse"] else 0)
            m.title = a['title']
            m.environment = a['environment']
            m.save_limit = a['saves']
            if a['starts'] != sum(o.type == 6001 for o in m.objects):
                index = m.set_starts(a['starts'])[0]
        elif op == "script_replace":
            if len(a['text'].encode()) > 1048576 or '\0' in a['text']:
                raise ValueError("Invalid or oversized script")
            a["text"].encode("latin1")
            m.wac = a["text"]
        elif op == "event":
            e = mission.Event() if a['number'] == len(m.events) else safe_index(m.events, a["number"])
            for k in RECORDS:
                setattr(e, k, a[k])
            if a['number'] == len(m.events):
                m.events.append(e)
        elif op == "area":
            row = a['row']
            if len(row) != 8 or not all(type(v) is int for v in row):
                raise ValueError("An area needs eight integers")
            if row[0] < 1 or row[1] >= row[2] or row[3] >= row[4] or row[7] not in (0, 1, 2) or (row[7] == 2 and row[5] >= row[6]):
                raise ValueError("Check the area number, bounds and height")
            if a["number"] == len(m.areas):
                m.areas.append(row)
            else:
                safe_index(m.areas, a['number'])
                m.areas[a['number']] = row
        else:
            raise ValueError("Unknown operation")
        self.selected = index

    def change(self, op, args):
        before = self.snapshot(), self.selected
        try:
            if op in ("undo", "redo"):
                source, target = (self.undo, self.redo) if op == "undo" else (self.redo, self.undo)
                if not source:
                    raise ValueError("No more history")
                snap, self.selected = source[-1]
                self.restore(snap)
                source.pop()
                target.append(before)
            else:
                self.edit(op, args)
                snap = self.snapshot()
                if snap != before[0]:
                    self.undo.append(before)
                    # Libraries share immutable buffers between snapshots. Count each only once.
                    def history_bytes():
                        buffers = {}
                        for snapshot, _ in self.undo:
                            for buf in snapshot[:4]:
                                buffers[id(buf)] = len(buf)
                            buffers[id(snapshot[-1])] = len(snapshot[-1])
                            for group in snapshot[4:-1]:
                                for buf in group.values():
                                    buffers[id(buf)] = len(buf)
                        return sum(buffers.values())
                    while len(self.undo) > 64 or len(self.undo) > 1 and history_bytes() > 160*1024*1024:
                        self.undo.pop(0)
                    self.redo.clear()
        except Exception:
            self.restore(before[0])
            self.selected = before[1]
            raise
        self.dirty = snap != self.saved
        self.revision += 1
        return self.status()

    def check(self):
        self.snapshot()
        warnings = []
        starts = self.inspect()["starts"]
        if not 1 <= starts <= 4:
            warnings.append("Expected one to four player starts")
        ids = Counter(o.id for o in self.m.objects if o.id)
        if any(n > 1 for n in ids.values()):
            warnings.append("Duplicate SSNs: " + ", ".join(str(k) for k,v in ids.items() if v > 1))
        report = ""
        tool = DIST / "tools" / ("mission_check.exe" if os.name == "nt" else "mission_check")
        if tool.is_file():
            with tempfile.TemporaryDirectory() as path:
                bms = Path(path) / "inspect.bms"
                self.write(bms)
                cmd = [str(tool), "--playtest", self.code, str(bms)]
                if bms.with_suffix('.wac').exists():
                    cmd.append(str(bms.with_suffix('.wac')))
                result = subprocess.run(cmd, capture_output=True, timeout=30)
                report = (result.stdout+result.stderr)[:100000].decode(errors="replace")
                if result.returncode:
                    warnings.append("Native mission checker found unsupported data")
        else:
            warnings.append("Build mission_check to include native script checks")
        return dict(warnings=warnings, report=report, revision=self.revision)

    def play(self, start, mode="solo", host="", port=17480, players=2, revive=False):
        if type(revive) is not bool or (revive and mode != "host"):
            raise ValueError("Only the host sets the revive rule")
        if mode not in ("solo", "host", "join"):
            raise ValueError("Invalid playtest mode")
        if mode != "solo":
            if type(port) is not int or not 1024 <= port <= 65535:
                raise ValueError("Enter a port from 1024 to 65535")
            if mode == "join":
                host = str(ipaddress.IPv4Address(host))
            elif type(players) is not int or not 2 <= players <= min(4, self.inspect()["starts"]):
                raise ValueError("Add enough player starts in Mission settings before hosting")
        if type(start) is not int or not 1 <= start <= self.inspect()["starts"]:
            raise ValueError("Invalid player start")
        if not self.client.is_file():
            raise ValueError("Build the playtest client first")
        for proc, tmp in self.launches[:]:
            if proc.poll() is not None:
                tmp.cleanup()
                self.launches.remove((proc, tmp))
        if self.launches:
            proc, tmp = self.launches[0]
            if mode != "solo" or self.playing != (self.scene, start, mode):
                raise ValueError("Close the previous playtest before changing mission or start")
            self.write(Path(tmp.name) / "test.bms", overwrite=True)
            return {"pid": proc.pid, "updated": True}
        tmp = tempfile.TemporaryDirectory(prefix="bhd-playtest-")
        bms = Path(tmp.name) / "test.bms"
        self.write(bms)
        paths = [self.root, bms]
        prefix = []
        if os.name != "nt" and self.client.suffix.lower() == ".exe":
            prefix = ["wine"]
            paths = [subprocess.check_output(["winepath", "-w", str(p)], timeout=30,
                                             stdin=subprocess.DEVNULL).decode().strip() for p in paths]
        exe = [*prefix, str(self.client)]
        game, filename = map(str, paths)
        cmd = [*exe, "--playtest", game, filename, "--base", self.code, "--start", str(start)]
        status = subprocess.run([*cmd, "--validate"], timeout=60, capture_output=True,
                                stdin=subprocess.DEVNULL, cwd=tmp.name)
        if status.returncode:
            error = (status.stderr or status.stdout).decode(errors="replace").strip()
            tmp.cleanup()
            raise ValueError(error[:500] or "The native client could not load this mission")
        if mode == "host":
            cmd = [*exe, "--host", game, self.code, str(players), str(port), "--map", filename]
            if revive:
                cmd.append("--revive")
        if mode == "join":
            cmd = [*exe, "--join", game, host, str(port), "--map", filename]
        proc = subprocess.Popen(cmd, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL,
                                stderr=subprocess.DEVNULL, cwd=tmp.name)
        self.playing = (self.scene, start, mode)
        self.launches.append((proc, tmp))
        return {"pid": proc.pid}
