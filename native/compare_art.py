"""Compare the same native camera with and without enhanced materials."""
from argparse import ArgumentParser
import json
from pathlib import Path
import re

from PIL import Image, ImageChops


def build(classic, enhanced, out):
    out.mkdir(parents=True, exist_ok=True)
    labels = {
        'BH00-aim': 'CAR15 sight',
        'BH13-seat': 'Little Bird passenger',
        'TS04-croc': 'Crocodile lunge',
        'TS07-briefing': 'Briefing at the airfield',
        'BH06-hip': 'Convoy',
        'TS08-hip': 'Dock lights',
        'TS04-hip': 'Helicopter cabin',
    }
    pairs = []
    for path in sorted(enhanced.glob('*.ppm')):
        if not re.fullmatch(r'(BH|TS)\d{2}-(aim|hip|seat|briefing|croc)', path.stem):
            continue
        key = path.stem
        with Image.open(classic / path.name) as a, Image.open(path) as b:
            if a.size != b.size or not ImageChops.difference(a, b).getbbox():
                raise ValueError(f'Check dimensions or unchanged frame for {key}')
            a.save(out / f'{key}-classic.png')
            b.save(out / f'{key}-enhanced.png')
        title = labels.get(key, 'Aiming' if key.endswith('-aim') else 'Mission start')
        pairs.append((key, f'{key[:4]}   {title}'))
    if not pairs:
        raise ValueError('No matching captures')
    order = list(labels)
    pairs.sort(key=lambda item: order.index(item[0]) if item[0] in labels else len(order))
    html = '''<!doctype html>
<html lang="en"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Black Hawk Down | Native graphics</title>
<style>
*{box-sizing:border-box}
body{background:#141714;color:#eee9db;font:16px/1.45 system-ui;margin:1rem auto;padding:0 14px;max-width:1052px}
header,nav{display:flex;align-items:center;flex-wrap:wrap;gap:.7rem}
h1{font:600 20px system-ui;margin:.3em auto .3em 0}
select,button{font:inherit;color:inherit;background:#232721;border:1px solid #666958;padding:6px 10px}
button{cursor:pointer}a{color:#eed4a3}
figure{position:relative;margin:12px 0;background:#090a08}
img{display:block;width:100%}
#new{position:absolute;inset:0;clip-path:inset(0 0 0 var(--split))}
#bar{position:absolute;top:0;bottom:0;left:var(--split);width:1px;background:white}
input{flex:1;accent-color:#c5ac79}p{color:#b8b9ac;margin:.5em 0}
</style>
<header><h1>Black Hawk Down</h1><button id="back" aria-label="Previous frame">‹</button>
<select aria-label="Camera" id="shot"></select><button id="forward" aria-label="Next frame">›</button></header>
<p id="caption"></p>
<nav><a id="left">Classic</a><input id="divider" aria-label="Compare frames" type="range" value="45"><a id="right">Enhanced</a></nav>
<figure id="stage"><img id="old" alt="Classic rendering"><img id="new" alt="Enhanced rendering"><div id="bar"></div></figure>
<p>Move the slider to compare. Open either label to see the full image. Both frames use the native x64 renderer at the same camera position.</p>
<script>
const frames=PAIRS, el=id=>document.getElementById(id);
for(const [stem,title] of frames)el("shot").add(new Option(title,stem));
function show(offset=0) {
 const select=el("shot");
 select.selectedIndex=(select.selectedIndex+offset+frames.length)%frames.length;
 const stem=select.value;
 el("old").src=el("left").href=stem+"-classic.png";
 el("new").src=el("right").href=stem+"-enhanced.png";
 el("caption").textContent=stem.endsWith("-croc")?"Observer camera with the player placed near the crocodile.":
 /-(seat|briefing)$/.test(stem)?"Observer camera near the starting position.":"First-person camera at mission start.";
}
el("back").onclick=()=>show(-1);
el("forward").onclick=()=>show(1);
el("shot").onchange=()=>show();
el("divider").oninput=()=>el("stage").style.setProperty("--split",el("divider").value+"%");
el("divider").oninput();show();
</script></html>'''
    (out / 'Comparison.html').write_text(html.replace('PAIRS', json.dumps(pairs)), encoding='utf-8')
    print(f'{len(pairs)} matched camera pairs')


if __name__ == '__main__':
    parser = ArgumentParser(description=__doc__)
    for name in ('classic', 'enhanced', 'out'):
        parser.add_argument(name, type=Path)
    build(**vars(parser.parse_args()))
