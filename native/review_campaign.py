"""Build a local review page from retail PNGs and native --classic --watch output."""

import argparse
import base64
import csv
from html import escape
import io
from pathlib import Path
import re

from PIL import Image


def frame(path, caption):
    with Image.open(path) as image:
        if image.size != (1024, 768):
            raise ValueError(f"Expected a 1024 by 768 frame in {path}")
        buf = io.BytesIO()
        image.convert("RGB").save(buf, "PNG")
    data = base64.b64encode(buf.getvalue()).decode("ascii")
    return (f'<figure><figcaption>{caption}</figcaption>'
            f'<img loading="lazy" width="1024" height="768" alt="{caption}" '
            f'src="data:image/png;base64,{data}"></figure>')


def report(retail, native, output):
    codes = sorted(p.stem for p in retail.glob("*.png") if re.fullmatch(r"(BH|TS)\d\d", p.stem))
    if not codes:
        raise ValueError("No retail mission frames found")
    sections = []
    for code in codes:
        with (native / f"{code}-timeline.tsv").open(encoding="cp1252", newline="") as f:
            rows = list(csv.DictReader(f, delimiter="\t"))
        if not rows or rows[-1]["kind"] != "stop":
            raise ValueError(f"Missing stop record in {code}")
        end = rows[-1]["value"]
        suffix = {"death": "dead", "timeout": "minute", "win": "end", "loss": "end"}[end]
        elapsed = int(rows[-1]["ms"]) / 1000
        lines = "".join(
            f'<tr><td>{int(r["ms"])/1000:.3f}</td><td>{escape(r["kind"])}</td>'
            f'<td>{escape(r["value"])}</td></tr>' for r in rows
        )
        sections.append(
            f'<section id="{code}"><h2>{code} <a href="#top">Back to missions</a></h2><article>'
            + frame(retail / f"{code}.png", "Retail 32-bit")
            + frame(native / f"{code}-hip.ppm", "Native 64-bit")
            + f'</article><details><summary>Native playback at {elapsed:.2f} seconds'
            + f' ({end})</summary><article>'
            + frame(native / f"{code}-{suffix}.ppm", "End of native check")
            + '<table><thead><tr><th>Seconds</th><th>Type</th><th>Value</th></tr></thead>'
            + f'<tbody>{lines}</tbody></table></article></details></section>'
        )
    nav = "".join(f'<a href="#{code}">{code}</a>' for code in codes)
    page = """<!doctype html><html lang="en"><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Campaign opening comparisons</title>
<style>
body{max-width:2100px;margin:auto;background:#141711;color:#faf9ee;padding:2%;font:16px system-ui}
a,summary{color:#e4c58e}summary{cursor:pointer;padding:12px 0}
nav,article{display:flex;gap:1rem;flex-wrap:wrap}figure,table{margin:0;flex:1 1 min(450px,100%)}
img{width:100%;height:auto}figcaption{margin-bottom:.4em}
section{margin:2rem 0;border-top:1px solid #676c58}h2 a{float:right;font:16px system-ui}
table{text-align:left;border-collapse:collapse;font-size:14px;font-variant-numeric:tabular-nums}
td,th{padding:.35rem;border-bottom:1px solid #50544a;overflow-wrap:anywhere}
</style><body id="top"><h1>Campaign openings</h1>
<p>Retail Windows captures and native offscreen frames at 1024 by 768.
The cameras and capture times differ. Open each timeline to see the first occurrence of each
native event, requested sounds and objective changes during up to one minute without input.
A timeout means the observation ended.</p>"""
    output.write_text(page + f"<nav>{nav}</nav>" + "".join(sections) + "</body></html>", encoding="utf-8")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("retail", type=Path)
    parser.add_argument("native", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    report(args.retail, args.native, args.output)
