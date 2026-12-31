"""Pair 1024 by 768 retail frames with native --classic --sequence captures."""

import argparse
import csv
from html import escape
import math
from pathlib import Path
import re

from PIL import Image

from review_campaign import frame


def compass(path):
    """Estimate heading from the green north marker on the default HUD."""
    with Image.open(path) as source:
        image = source.convert("RGB")
    if image.size != (1024, 768):
        raise ValueError(f"Unexpected resolution in {path}")
    bins = []
    for angle in range(360):
        a = math.radians(angle)
        count = 0
        for radius in range(78, 95):
            x = round(916 - radius * math.sin(a))
            y = round(604 - radius * math.cos(a))
            r, g, b = image.getpixel((x, y))
            # Reject the dim green world behind the ring under goggles.
            count += g > 110 and g > 2 * r and g > 2 * b
        bins.append(count)
    scores = [sum(bins[(d + offset) % 360] for offset in range(-4, 5)) for d in range(360)]
    best = max(range(360), key=scores.__getitem__)
    return best if scores[best] >= 35 else None


def bearing(angle):
    return "compass unavailable" if angle is None else f"about {angle}°"


def report(retail, native, code, output):
    if not re.fullmatch(r"(BH|TS)\d\d", code):
        raise ValueError("Expected a mission code such as BH01")
    with (native / f"{code}-timeline.tsv").open(encoding="cp1252", newline="") as log:
        rows = list(csv.DictReader(log, delimiter="\t"))
    if not rows or rows[-1]["kind"] != "stop":
        raise ValueError("Missing stop record")
    positions = {int(row["ms"]) // 1000: row for row in rows if row["kind"] == "position"}
    stop = rows[-1]
    stop_time = int(stop["ms"]) / 1000
    sections = []
    differences = []
    for path in sorted(retail.glob(f"{code}-[0-9][0-9][0-9].png")):
        second = int(path.stem[-3:])
        other = native / (path.stem + ".ppm")
        if second not in positions or not other.is_file():
            continue
        row = positions[second]
        x, y, z, yaw, hp = row["value"].split()
        heading = compass(path)
        observed = compass(other)
        delta = ""
        if heading is not None and observed is not None:
            difference = abs(math.remainder(observed - heading, 360))
            differences.append((difference, second))
            delta = f" · difference {difference:.1f}°"
        left = frame(path, f"Retail 32-bit · {second} s · {bearing(heading)}")
        right = frame(other, f'Native 64-bit · {int(row["ms"])/1000:.3f} s · '
                      f'{bearing(observed)} · yaw {float(yaw):.1f}° · {int(hp)} HP')
        sections.append(f'<section><h2>{second} seconds{delta}</h2>{left}{right}</section>')
    if not sections:
        raise ValueError("No matching timed images")
    if differences:
        worst, when = max(differences)
        print(f"Max estimated heading difference {worst:.1f} degrees at {when} s")
    end = escape(stop["value"])
    last = "dead" if end == "death" else "end"
    final = frame(native / f"{code}-{last}.ppm", f"Native 64-bit · {stop_time:.3f} s · {end}")
    later = sorted(p for p in retail.glob(f"{code}-[0-9][0-9][0-9].png")
                   if int(p.stem[-3:]) > stop_time)
    extra = "".join(frame(p, f"Retail 32-bit · {int(p.stem[-3:])} s") for p in later[:2])
    output.write_text(f"""<!doctype html><html lang="en"><meta charset="utf-8">
<title>{code} timed comparison</title>
<style>
body{{background:#171917;color:#eee;font:16px system-ui;margin:2vw}}
section{{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:12px}}
h2{{grid-column:1/-1;font-size:18px;margin-bottom:0}}
figure{{margin:0}}figcaption{{padding:6px 0;color:#bfcaba}}
img{{width:100%;height:auto}}p{{max-width:75ch}}
</style><h1>{code} timed comparison</h1>
<p>Both players held fire. Retail time starts when the briefing closes.
The native simulation advances in 50 ms steps after its first 16 ms.
Both bearings are estimates from the radar. Native camera yaw comes from the log.</p>
<p>{len(sections)} matched frames. The native run ended at {stop_time:.3f} seconds ({end}).</p>
{''.join(sections)}
<h2>End of the native run and subsequent retail frames</h2>
<section>{final}{extra}</section></html>""", encoding="utf-8")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("retail", type=Path)
    parser.add_argument("native", type=Path)
    parser.add_argument("code")
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    report(args.retail, args.native, args.code, args.output)
