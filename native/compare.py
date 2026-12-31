"""Build a local gallery from capture.sh output and reviewed retail screenshots."""
import argparse
import html
import json
import re
from pathlib import Path

from PIL import Image, ImageChops, ImageStat


def write_frame(source, dest):
    with Image.open(source) as image:
        frame = image.convert("RGB")
    if min(frame.size) < 200 or max(frame.size) > 8192:
        raise ValueError(f"Unexpected dimensions in {source}")
    if max(ImageStat.Stat(frame).stddev) < 1:
        raise ValueError(f"Flat frame in {source}")
    frame.save(dest)
    return frame


def compare(classic, wide, retail, out):
    out.mkdir(parents=True, exist_ok=True)
    codes = sorted(p.name[:4] for p in classic.glob("????-hip.ppm")
                   if re.fullmatch(r"(BH|TS)[0-9]{2}", p.name[:4]))
    if not codes:
        raise ValueError("No classic captures")
    data = []
    for code in codes:
        rows = []
        for directory, size in ((classic, (1024, 768)), (wide, (960, 540))):
            frames = []
            for pose in ("hip", "aim"):
                name = f"{code}-{size[0]}-{pose}.png"
                frame = write_frame(directory / f"{code}-{pose}.ppm", out / name)
                if frame.size != size:
                    raise ValueError(f"Expected {size} for {name}, got {frame.size}")
                frames.append(frame)
                rows.append(name)
            if ImageChops.difference(*frames).getbbox() is None:
                raise ValueError(f"{code} has identical hip and aim frames at {size}")
        reference = retail / f"{code}.png"
        if reference.is_file():
            dest = f"{code}-retail.png"
            if write_frame(reference, out / dest).size != (1024, 768):
                raise ValueError(f"Review retail dimensions for {code}")
        else:
            dest = None
        data.append(dict(code=code, native=rows, retail=dest))
    (out / "frames.json").write_text(json.dumps(data, indent=2) + "\n")
    count = sum(bool(i["retail"]) for i in data)
    document = ['''<!doctype html><html lang="en"><meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Black Hawk Down mission starts</title>
<style>
body{margin:0 auto;max-width:2080px;padding:20px;background:#121612;color:#eeeadd;font:16px system-ui}
nav{display:flex;flex-wrap:wrap;gap:1rem;padding:15px 0}a{color:#d5cba4}
article{display:grid;gap:14px;grid-template-columns:repeat(auto-fit,minmax(min(440px,100%),1fr))}
figure{margin:0}figcaption{margin:.6em 0}img{width:100%;height:auto}
p{max-width:78ch;line-height:1.5}h2{margin-top:2em}summary{cursor:pointer;padding:1rem 0}
</style><h1 id="top">Mission starts</h1>''',
                f"<p>{count} retail captures and {len(data)} native starts. "
                "Retail captures come from the Windows game under Wine. Native captures use the "
                "offscreen x64 renderer. Camera direction, timing, loadout and vehicle positions can differ. "
                "Select a frame for full resolution.</p><nav>"]
    for item in data:
        code = item["code"]
        document.append(f'<a href="#{code}">{code}</a>')
    document.append("</nav>")

    def figure(name, label):
        if name is None:
            return "<p>Retail capture pending.</p>"
        label = html.escape(label)
        return (f'<figure><figcaption>{label}</figcaption><a href="{name}">'
                f'<img loading="lazy" alt="{label}" src="{name}"></a></figure>')

    for item in data:
        code, frames = item["code"], item["native"]
        document.extend([f'<h2 id="{code}">{code}</h2><article>',
                         figure(item["retail"], "Retail 32-bit"),
                         figure(frames[0], "Native 64-bit"), "</article>",
                         "<details><summary>Aiming and widescreen</summary><article>",
                         figure(frames[1], "Aiming at 1024 × 768"),
                         figure(frames[2], "Widescreen at 960 × 540"),
                         figure(frames[3], "Aiming at 960 × 540"),
                         '</article></details><a href="#top">Mission list</a>'])
    (out / "Comparison.html").write_text("".join(document) + "</html>", encoding="utf-8")
    print(f"{len(data)} native starts, {count} retail references")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("classic", "wide", "retail", "out"):
        parser.add_argument(name, type=Path)
    compare(**vars(parser.parse_args()))
