"""Headless native scene checks. Inputs are a private copy of the open document."""
import os
from pathlib import Path
import struct
import subprocess
import tempfile
import zlib


def png(frame):
    width, height = 960, 540
    if len(frame) != width * height * 4:
        raise ValueError("Incomplete native frame")

    def chunk(tag, data):
        body = tag + data
        return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body))

    # The native view returns little-endian BGRX. Encode RGB scanlines without filters.
    rgb = bytearray(width*3)
    pixels = bytearray()
    for i in range(0, len(frame), width*4):
        row = frame[i:i+width*4]
        for channel in range(3):
            rgb[channel::3] = row[2-channel::4]
        pixels.append(0)
        pixels.extend(rgb)
    return (b"\x89PNG\r\n\x1a\n" +
            chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0)) +
            chunk(b"IDAT", zlib.compress(pixels, 3)) + chunk(b"IEND", b""))


def timeline(data):
    samples, changes = [], []
    last, total = None, 0
    for row in data.decode("ascii").splitlines():
        fields, delta = row.split("|")
        parts = fields.split()
        tick = int(parts[0])
        result = ("running", "blue_win", "red_win")[int(parts[8])]
        entry = dict(seconds=tick/20, position=list(map(float, parts[1:4])),
                     health=int(parts[4]), carrier=int(parts[5]), fired=int(parts[6]),
                     unsupported=int(parts[7]), result=result,
                     objectiveMasks=dict(visible=int(parts[9]), complete=int(parts[10]), failed=int(parts[11])))
        if len(parts) > 12:
            entry["watched"] = dict(position=list(map(float, parts[12:15])), alive=bool(int(parts[15])))
        if len(parts) == 20:
            team, group, route, waypoint = map(int, parts[16:])
            entry["watched"].update(team=team, group=group, route=route, waypoint=waypoint)
        elif len(parts) not in (12, 16):
            raise ValueError("Unexpected watched object fields")
        # Preserve brief transfers even between one-second position samples.
        state = parts[4:12] + parts[15:]
        if not tick or tick % 20 == 0 or state != last:
            samples.append(entry)
        last = state
        for word in delta.split():
            number, phase = map(int, word.split(":"))
            total += 1
            if total <= 512:
                changes.append(dict(seconds=tick/20, event=number, state=("reset", "pending", "fired")[phase]))
    if not samples:
        raise ValueError("No simulation samples")
    if samples[-1] != entry:
        samples.append(entry)
    return dict(samples=samples, changes=changes, omitted=total-len(changes))


def simulate(project, dist, capture=False, start=1, seconds=5, ssn=None):
    if type(seconds) is not int or not 0 <= seconds <= 30:
        raise ValueError("Choose a whole number of seconds from 0 to 30")
    if type(start) is not int or not 1 <= start <= project.inspect()["starts"]:
        raise ValueError("Choose an existing player start")
    if ssn is not None:
        project.find(ssn)
    exe = dist / "editor" / ("trace.exe" if os.name == "nt" else "trace")
    if not exe.is_file():
        raise ValueError("Build the editor simulation helper first")
    with tempfile.TemporaryDirectory(prefix="bhd-probe-") as folder:
        bms = Path(folder) / "probe.bms"
        project.write(bms)
        command = [str(exe), str(project.root), str(bms), project.code, str(start),
                   str(seconds*20), str(ssn or 0), "capture" if capture else "trace"]
        try:
            proc = subprocess.run(command, stdin=subprocess.DEVNULL, capture_output=True,
                                  timeout=40, cwd=folder)
        except subprocess.TimeoutExpired:
            raise ValueError("Simulation exceeded 40 seconds. Request a shorter run.") from None
        if proc.returncode:
            raise ValueError("Cannot simulate this mission. Check the start, script and installed assets.")
        if capture:
            return png(proc.stdout)
        return dict(code=project.code, revision=project.revision, start=start, ssn=ssn,
                    input="neutral", step=0.05, **timeline(proc.stdout))
