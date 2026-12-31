"""Private files adjacent to a loose BMS. Never change installed archives."""
import base64
import io
import math
from pathlib import Path
import re
import struct
import tempfile
import wave

VOICE = re.compile(r"[A-Za-z0-9_-]{1,48}\.wav")
CELL = struct.Struct("<hhii")
LIMIT = 262144
EMPTY = b"BHDTERR1" + struct.pack("<i", -1)
SHOT = "x y z yaw pitch duration ease voice subtitle".split()
CUE = "time event duration voice subtitle".split()


def integer(n, low, high):
    if type(n) is not int or not low <= n <= high:
        raise ValueError(f"Expected an integer from {low} to {high}")
    return n


def check_cell(x, y, z, color):
    for v in (x, y):
        integer(v, -32768, 32767)
    integer(z, -1, 65535)
    integer(color, -1, 0xffffff)


LAYERED = struct.Struct("<hhiiI")
TILE_BYTES = 128 * 128 * 3
LAND_MAX = 12 + 3*(4+TILE_BYTES) + LAYERED.size*LIMIT


def unpack_land(data):
    if not 12 <= len(data) <= LAND_MAX or data[:8] not in (b"BHDTERR1", b"BHDTERR2"):
        raise ValueError("Invalid terrain grid")
    layers = [(0, b"")]*3
    offset, layout = 12, CELL
    if data[:8] == b"BHDTERR2":
        layout = LAYERED
        for k in range(3):
            if offset+4 > len(data):
                raise ValueError("Missing material slot")
            repeat = integer(struct.unpack_from("<I", data, offset)[0], 0, 128)
            offset += 4
            if repeat:
                layers[k] = repeat, data[offset:offset+TILE_BYTES]
                offset += TILE_BYTES
    size = len(data)-offset
    if size < 0 or size % layout.size or size > layout.size*LIMIT:
        raise ValueError("Invalid terrain records")
    mask = sum(255 << (8*i) for i, (repeat, _) in enumerate(layers) if repeat)
    values = {}
    for x, y, z, color, *weights in layout.iter_unpack(memoryview(data)[offset:]):
        check_cell(x, y, z, color)
        opacity = weights[0] if weights else 0
        if opacity & ~mask or (x,y) in values:
            raise ValueError("Missing ground texture or duplicate cell")
        values[x,y] = z, color, opacity
    return layers, values


def edit(data, args):
    layers, values = unpack_land(data)
    level = integer(args.get("water", struct.unpack_from("<i", data, 8)[0]), -1, 65535)
    if args.get("clear"):
        values.clear()
    if "tile" in args:
        tile = args["tile"]
        k = integer(tile["slot"], 1, 3)-1
        repeat = integer(tile["repeat"], 0, 128)
        if repeat:
            rgb = layers[k][1]
            if "rgb" in tile:
                rgb = base64.b64decode(tile["rgb"], validate=True)
            if len(rgb) != TILE_BYTES:
                raise ValueError("Choose a 128 by 128 RGB ground texture")
            layers[k] = repeat, rgb
        else:
            layers[k] = 0, b""
            values = {pos:(z,c,w & ~(255 << (8*k))) for pos,(z,c,w) in values.items()}
            values = {pos:v for pos,v in values.items() if v != (-1,-1,0)}
    mask = sum(255 << (8*i) for i,(repeat,_) in enumerate(layers) if repeat)
    for row in args.get("cells", []):
        x, y, z, c, *opacity = row
        check_cell(x, y, z, c)
        if len(opacity)>1:
            raise ValueError("Unexpected ground channels")
        w = integer(opacity[0],0,0xffffff) if opacity else values.get((x,y),(-1,-1,0))[2]
        if w & ~mask:
            raise ValueError("Choose a ground texture before painting")
        if z == c == -1 and not w:
            values.pop((x,y), None)
        else:
            values[x,y] = z,c,w
    if len(values) > LIMIT:
        raise ValueError("Terrain patch exceeds 262,144 edited samples")
    result = bytearray(b"BHDTERR2" if mask else b"BHDTERR1")
    result.extend(struct.pack("<i", level))
    if mask:
        for repeat, rgb in layers:
            result.extend(struct.pack("<I", repeat))
            result.extend(rgb)
    for (x, y), (z, c, w) in sorted(values.items()):
        result.extend(LAYERED.pack(x,y,z,c,w) if mask else CELL.pack(x,y,z,c))
    return bytes(result)


def voice(name, data):
    if not VOICE.fullmatch(name) or len(data) > 8*1024**2:
        raise ValueError("Choose a WAV up to 8 MiB. Use letters, numbers, underscores and hyphens.")
    if name[:-4].upper() in {"CON","PRN","AUX","NUL"} or re.fullmatch(r"(COM|LPT)\d", name[:-4].upper()):
        raise ValueError("Reserved voice name")
    try:
        with wave.open(io.BytesIO(data)) as f:
            if (f.getsampwidth() != 2 or f.getnchannels() not in (1, 2) or
                    not 8000 <= f.getframerate() <= 48000 or not f.getnframes() or
                    len(f.readframes(f.getnframes())) != f.getnframes()*2*f.getnchannels()):
                raise ValueError("Use 16-bit mono or stereo PCM at 8 to 48 kHz")
    except (EOFError, wave.Error, struct.error) as exc:
        raise ValueError("Invalid PCM WAV") from exc


def number(n, low, high):
    if type(n) not in (int, float) or not math.isfinite(n) or not low <= n <= high:
        raise ValueError(f"Expected a number from {low} to {high}")


def encode(script, voices):
    lines = ["BHDCINE1"]
    for kind in ("intro", "outro", "cues"):
        cue = kind == "cues"
        rows = script[kind]
        if not isinstance(rows, list) or len(rows) > (128 if cue else 64):
            raise ValueError("Too many cinematic entries")
        for row in rows:
            if cue:
                number(row["time"], 0, 3600)
                integer(row["event"], -1, 65535)
            else:
                for key in ("x","y","z"):
                    number(row[key], -32768, 32768)
                number(row["pitch"], -89, 89)
                number(row["yaw"], -360, 360)
                if row["ease"] not in ("linear","smooth","hold"):
                    raise ValueError("Unknown camera motion")
            number(row["duration"], .25, 120)
            text = row["subtitle"]
            if len(text.encode()) > 240 or any(ord(c)<32 or ord(c)==127 for c in text):
                raise ValueError("Subtitle must be one line up to 240 UTF-8 bytes")
            if row["voice"] and row["voice"] not in voices:
                raise ValueError("Missing voice file")
            fields = [str(row[key]) for key in (CUE if cue else SHOT)]
            lines.append("\t".join(["cue" if cue else kind, *fields]))
    return ("\n".join(lines)+"\n").encode()


def decode(data):
    header, *rows = data.decode().split("\n")
    if header != "BHDCINE1":
        raise ValueError("Invalid cinematic header")
    result = dict(intro=[], outro=[], cues=[])
    for line in rows:
        if not line:
            continue
        kind, *values = line.split("\t")
        keys = CUE if kind == "cue" else SHOT
        if len(values) != len(keys) or kind not in ("intro","outro","cue"):
            raise ValueError("Invalid cinematic row")
        result["cues" if kind == "cue" else kind].append({
            key: v if key in ("voice","subtitle","ease") else int(v) if key=="event" else float(v)
            for key, v in zip(keys, values)})
    return result


def bounded(path, limit):
    if path.is_symlink() or not path.is_file() or path.stat().st_size > limit:
        raise ValueError("Invalid project file")
    return path.read_bytes()


def read(bms=None):
    land, cinema, voices = EMPTY, b"BHDCINE1\n", {}
    if bms:
        path = bms.with_suffix(".land")
        if path.exists():
            land = bounded(path, LAND_MAX)
            unpack_land(land)
            integer(struct.unpack_from("<i", land, 8)[0], -1, 65535)
        path = bms.parent/"voices"
        if path.is_symlink():
            raise ValueError("Unsupported voices link")
        if path.exists():
            for asset in path.glob("*.wav"):
                sound = bounded(asset, 8*1024**2)
                voice(asset.name, sound)
                voices[asset.name] = sound
                if sum(map(len, voices.values())) > 64*1024**2 or len(voices)>256:
                    raise ValueError("Too many voice files")
        path = bms.with_suffix(".cine")
        if path.exists():
            cinema = bounded(path, 256*1024)
            encode(decode(cinema), voices)
    return land, cinema, voices


def write(bms, mission, land, cinema, voices, overwrite=False, studio=None, extra=None):
    folder = bms.parent
    if (folder/"voices").is_symlink():
        raise ValueError("Unsupported voices link")
    targets = {bms.with_suffix(".land"): land, bms.with_suffix(".cine"): cinema}
    for suffix, content in (extra or {}).items():
        targets[bms.with_suffix(suffix)] = content
    if studio is not None:
        targets[bms.with_suffix(".studio")] = studio
    if voices:
        (folder/"voices").mkdir(exist_ok=True)
        targets.update({folder/"voices"/k: data for k, data in voices.items()})
    # Stage all additions first. Restore the prior files if the BMS pair fails.
    with tempfile.TemporaryDirectory(dir=folder) as temp:
        staged = {}
        for i, (path, data) in enumerate(targets.items()):
            if path.is_symlink() or path.exists() and (not overwrite or not path.is_file()):
                raise ValueError("Unexpected file in project folder")
            pending = Path(temp)/str(i)
            pending.write_bytes(data)
            staged[path] = pending
        changed = {}
        try:
            for path, pending in staged.items():
                backup = None
                if path.exists():
                    backup = pending.with_suffix(".previous")
                    path.replace(backup)
                changed[path] = backup
                pending.replace(path)
            mission.save(bms, overwrite=overwrite)
        except Exception:
            for path, backup in changed.items():
                if backup:
                    backup.replace(path)
                else:
                    path.unlink(missing_ok=True)
            raise
