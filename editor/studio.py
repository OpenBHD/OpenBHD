"""Bounded project assets and keyframes. Authoring data stays outside native saves."""
import base64
import json
import re
import struct

if __package__:
    from .extensions import bounded, integer, number
else:
    from extensions import bounded, integer, number

MIB = 1024 ** 2
NAME = r"[A-Za-z0-9_-]{1,48}"
ASSET = NAME + r"\.(?:glb|gltf|obj|stl|ply|png)"
GROUP = r"(?:all|0|[1-9][0-9]{0,4})"
AXES = ("x", "y", "z", "rx", "ry", "rz", "scale")


def check_name(name, asset=False):
    if not isinstance(name, str) or not re.fullmatch(ASSET if asset else NAME, name):
        raise ValueError("Invalid library name or extension")
    if re.fullmatch(r"CON|PRN|AUX|NUL|COM\d|LPT\d", name.split('.')[0].upper()):
        raise ValueError("Reserved name")
    return name


def encode_track(track):
    if not isinstance(track, dict) or set(track) != {"version", "type", "fps", "frames", "loop", "keys"}:
        raise ValueError("Expected a versioned animation track")
    integer(track["version"], 1, 1)
    integer(track["type"], 1, 65535)
    integer(track["fps"], 1, 60)
    frames = integer(track["frames"], 1, 3600)
    keys = track["keys"]
    if type(track["loop"]) is not bool or not isinstance(keys, list) or not 1 <= len(keys) <= 2048:
        raise ValueError("Use a loop flag and 1 to 2048 keys")
    seen = set()
    for k in keys:
        if not isinstance(k, dict) or set(k) != {"group", "frame", "ease", *AXES}:
            raise ValueError("Missing or unknown keyframe fields")
        frame = integer(k["frame"], 0, frames)
        group = k["group"]
        if not isinstance(group, str) or not re.fullmatch(GROUP, group) or group != "all" and int(group) > 65535:
            raise ValueError("Invalid animation group")
        if k["ease"] not in ("linear", "smooth", "hold") or (group, frame) in seen:
            raise ValueError("Duplicate frame or unsupported interpolation")
        seen.add((group, frame))
        for axis in AXES:
            bound = 3600 if axis.startswith("r") else 1000
            if axis == "scale":
                number(k[axis], .01, 100)
            else:
                number(k[axis], -bound, bound)
    return json.dumps(track, allow_nan=False, separators=(',', ':')).encode()


def decode_asset(name, data):
    check_name(name, True)
    if not isinstance(data, str) or len(data) > 43*MIB:
        raise ValueError("Invalid asset payload")
    raw = base64.b64decode(data, validate=True)
    if not 1 <= len(raw) <= 32*MIB:
        raise ValueError("Choose a nonempty file up to 32 MiB")
    if name.endswith('.png'):
        if len(raw) < 33 or not raw.startswith(b"\x89PNG\r\n\x1a\n\0\0\0\rIHDR"):
            raise ValueError("Expected PNG")
        w, h = struct.unpack_from(">II", raw, 16)
        if not 1 <= w <= 8192 or not 1 <= h <= 8192 or w*h > 16777216:
            raise ValueError("Maximum texture size is 16 megapixels")
    if name.endswith('.glb') and raw[:12] != struct.pack("<4sII", b"glTF", 2, len(raw)):
        raise ValueError("Expected GLB 2")
    return raw


def update(items, name, data, maximum):
    if name not in items and any(k.lower() == name.lower() for k in items):
        raise ValueError("Name differs only by case")
    result = {**items, name: data}
    if len(result) > 128 or sum(map(len, result.values())) > maximum*MIB:
        raise ValueError(f"Library limit is 128 entries and {maximum} MiB")
    return result


def read(folder):
    tracks, assets = {}, {}
    if folder is not None:
        path = folder / "mission.studio"
        if path.is_symlink():
            raise ValueError("Library links are unsupported")
        if path.exists():
            data = json.loads(bounded(path, 96*MIB))
            if data.get("version") != 1:
                raise ValueError("Unknown project library version")
            for key, track in data["animations"].items():
                tracks = update(tracks, check_name(key), encode_track(track), 8)
            for key, contents in data["assets"].items():
                assets = update(assets, key, decode_asset(key, contents), 64)
    return tracks, assets


def encode(tracks, assets):
    return json.dumps(dict(version=1, animations={k: json.loads(v) for k, v in tracks.items()},
                           assets={k: base64.b64encode(v).decode() for k, v in assets.items()}),
                      separators=(',', ':')).encode()


def catalog(p):
    return dict(revision=p.revision, animations=sorted(p.animations), voices=sorted(p.voices),
                assets={k: len(v) for k, v in sorted(p.assets.items())})


def dispatch(p, op, args):
    if op == "asset_list":
        return catalog(p)
    if op == "animation_read":
        return json.loads(p.animations[check_name(args["name"])])
    if op == "asset_read":
        data = p.assets[check_name(args["name"], True)]
        start = integer(args.get("offset", 0), 0, len(data))
        count = integer(args.get("count", len(data)), 1, 32*MIB)
        return dict(total=len(data), offset=start, data=base64.b64encode(data[start:start+count]).decode())
    p.change(op, args)
    return catalog(p)

OPS = {"animation_save", "animation_read", "asset_list", "asset_add", "asset_read", "asset_remove"}
