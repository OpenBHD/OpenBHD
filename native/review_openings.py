"""Review neutral retail openings against native --classic --opening output."""

import argparse
from html import escape
import math
from pathlib import Path
import re

from PIL import Image, ImageChops, ImageStat

from review_campaign import frame
from review_sequence import bearing, compass


def radar_error(reference, capture):
    """Mean absolute RGB channel difference inside the 1024 by 768 compass."""
    radius = 84
    bounds = (916 - radius, 604 - radius, 916 + radius, 604 + radius)
    mask = Image.new("L", (2 * radius, 2 * radius))
    mask.putdata([255 if x*x + y*y < radius*radius else 0
                  for y in range(-radius, radius) for x in range(-radius, radius)])
    with Image.open(reference) as a, Image.open(capture) as b:
        if a.size != (1024, 768) or b.size != a.size:
            raise ValueError(f"Expected matching 1024 by 768 frames for {capture}")
        difference = ImageChops.difference(a.crop(bounds).convert("RGB"),
                                          b.crop(bounds).convert("RGB"))
    return sum(ImageStat.Stat(difference, mask).mean) / 3


def report(retail, native, log, output):
    rows = {}
    for line in log.read_text().splitlines():
        match = re.fullmatch(r"((?:BH|TS)\d\d) yaw ([0-9.+eE-]+) health (\d+)", line)
        if not match:
            raise ValueError(f"Unexpected capture log entry {line!r}")
        code, yaw, hp = match.groups()
        if code in rows or not math.isfinite(float(yaw)):
            raise ValueError(f"Invalid or repeated capture {code}")
        rows[code] = float(yaw), int(hp)
    if not rows:
        raise ValueError("No opening frames")
    nav = []
    sections = []
    errors = []
    print("mission\tretail_estimate\tnative_estimate\tyaw\tdifference\tradar_error")
    for code, (yaw, hp) in sorted(rows.items()):
        reference = retail / f"{code}.png"
        estimate = compass(reference)
        other = native / f"{code}-opening.ppm"
        observed = compass(other)
        delta = "unknown"
        if estimate is not None and observed is not None:
            delta = f"{abs(math.remainder(observed - estimate, 360)):.1f}°"
        error = radar_error(reference, other)
        errors.append(error)
        print(f"{code}\t{estimate}\t{observed}\t{yaw:.1f}\t{delta}\t{error:.2f}")
        nav.append(f'<a href="#{code}">{code}</a>')
        left = frame(reference, f"Retail 32-bit · {bearing(estimate)}")
        right = frame(other, f"Native 64-bit · {bearing(observed)} · yaw {yaw:.1f}° · {hp} HP")
        sections.append(f'<section id="{code}"><h2>{code} · heading difference '
                        f'{escape(delta)} · radar error {error:.1f}</h2>{left}{right}</section>')
    output.write_text(f"""<!doctype html><html lang="en"><meta charset="utf-8">
<title>BHD neutral openings</title>
<style>
body{{background:#171917;color:#eee;font:16px system-ui;margin:2vw}}
section{{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:12px}}
h2{{grid-column:1/-1;font-size:18px;margin-bottom:0}}
figure{{margin:0}}figcaption{{padding:6px 0;color:#bfcaba}}
img{{width:100%;height:auto}}p{{max-width:76ch}}
nav{{position:sticky;top:0;background:#171917;padding:.6em 0;z-index:3}}
label{{cursor:pointer;margin-right:1em}}
figure{{overflow:hidden}}
img{{display:block}}
figcaption{{position:relative;background:#171917;z-index:1}}
body:has(#radar:checked) figure img{{width:400%;margin:-187.5% 0 0 -300%}}
body:has(#hud:checked) figure img{{margin-top:-49%}}
@media(max-width:720px){{section{{grid-template-columns:1fr}}}}
a{{color:#c2d7a0;display:inline-block;padding:.2em}}section{{scroll-margin-top:8em}}
</style><h1>Campaign openings</h1>
<p>Retail 1.4.0.20 under Wine at 1024 by 768. The pointer was parked at (320, 240)
before Return. Most frames are about four seconds after dismissal. BH01 is at
three seconds and training starts automatically. Native frames use 4.016 seconds
of simulation. Vehicle positions and animation phases can differ.</p>
<p>Both bearings come from the radar marker. Native camera yaw comes from the player state. Similar angles alone cannot verify the route, camera or HUD.</p>
<p>Mean radar error {sum(errors)/len(errors):.1f} on a scale of 0 to 255.
This measures the absolute difference per colour channel within 84 pixels of the radar centre.
Camera movement and the scene behind the transparent map affect the score.</p>
<nav><input type="radio" name="view" id="full" checked><label for="full">Full frame</label>
<input type="radio" name="view" id="radar"><label for="radar">Radar</label>
<input type="radio" name="view" id="hud"><label for="hud">HUD</label><br>{' '.join(nav)}</nav>{''.join(sections)}</html>""", encoding="utf-8")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("retail", "native", "log", "output"):
        parser.add_argument(name, type=Path)
    args = parser.parse_args()
    report(args.retail, args.native, args.log, args.output)
