"""Recover editor mesh associations from disposable MIS probes and seek traces.

Use an owned sample.mis and unmodified editor archives. Run one fresh editor
per probe. A previous map's mesh cache invalidates read-order observations.
"""
import argparse
from pathlib import Path
import random
import re
import struct

from pff import files, missions
from bms import layout


def probes(root):
    types = set()
    for _, data in missions(root):
        for offset in layout(data)[0]:
            types.add(struct.unpack_from("<H", data, offset)[0])
    ids = sorted(types)
    if len(ids) != 744:
        raise ValueError("Unexpected game version or incomplete campaign set")
    # The first 90 IDs are distinct structures. Reverse their order as an
    # independent check, then use them as separators in the other probes.
    markers, items = ids[:90], ids[90:]
    yield "q0", markers
    yield "reverse", markers[::-1]
    for prefix, offset in (("v", 1), ("x", 41)):
        if prefix == "x":
            random.Random(301).shuffle(items)
        for start in range(0, len(items), 40):
            seq = []
            for i, item in enumerate(items[start:start+40]):
                seq.extend([markers[(offset + 5 * (start // 40) + i) % 90], item])
            yield prefix + str(start // 40), seq


def generate(root, out):
    out.mkdir(parents=True, exist_ok=False)
    sample = (root / "sample.mis").read_text("latin1")
    header, rest = sample.split("begin item 1\n", 1)
    template = "begin item 1\n" + rest.split("end item", 1)[0] + "end item\n\n"
    for name, seq in probes(root):
        data = header.replace("num_items 118", f"num_items {len(seq)+1}")
        for index, item in enumerate(seq):
            data += (template.replace("begin item 1", f"begin item {index+1}")
                     .replace("  id 123\n", f"  id {index+200}\n")
                     .replace("type_id 1098", f"type_id {item}")
                     .replace("Warehouse used for weapons storage", "check"))
        (out / f"{name}.mis").write_bytes(data.replace("\n", "\r\n").encode("latin1"))


def recover(root, traces):
    offsets = {start: key for archive in ("med.pff", "resource.pff", "localres.pff", "EXP1.PFF")
               for key, start, _ in files(root / archive)}

    def reads(name):
        log = (traces / f"{name}.trace").read_text()
        seeks = re.findall(r"lseek\(\d+, (\d+), SEEK_SET", log)
        keys = [offsets.get(int(v)) for v in seeks]
        if "trntile10.tga" not in keys:
            raise ValueError(f"No terrain load in {name}")
        start = len(keys) - keys[::-1].index("trntile10.tga")
        result = []
        for key in keys[start:]:
            if key and key.endswith(".3di") and (not result or result[-1] != key[:-4]):
                result.append(key[:-4])
        return result

    batches = dict(probes(root))
    first = reads("q0")
    if len(first) != 90 or len(set(first)) != 90 or reads("reverse") != first[::-1]:
        raise ValueError("Editor reference series did not reproduce")
    models = dict(zip(batches["q0"], first))
    for name, seq in list(batches.items())[2:]:
        trace = reads(name)
        markers = [models[i] for i in seq[::2]]
        if trace[:1] != markers[:1] or [v for v in trace if v in markers] != markers:
            raise ValueError(f"Out-of-order reference meshes in {name}")
        for item, marker in zip(seq[1::2], markers):
            i = trace.index(marker) + 1
            # No read occurs when the item lacks a mesh or shares a
            # cached mesh. Never shift subsequent IDs to fill a gap.
            if i == len(trace) or trace[i] in markers:
                continue
            if i + 1 < len(trace) and trace[i+1] not in markers:
                raise ValueError(f"Ambiguous mesh at {item} in {name}")
            if models.setdefault(item, trace[i]) != trace[i]:
                raise ValueError(f"Conflicting associations at {item}")
    for item, mesh in sorted(models.items()):
        if not re.fullmatch("[a-z0-9_]+", mesh):
            raise ValueError("Invalid model stem")
        print(f'{{{item}, "{mesh}"}},')


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action", choices=("generate", "recover"))
    parser.add_argument("game", type=Path)
    parser.add_argument("directory", type=Path)
    args = parser.parse_args()
    (generate if args.action == "generate" else recover)(args.game, args.directory)
