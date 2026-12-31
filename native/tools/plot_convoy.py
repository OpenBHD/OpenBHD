"""Plot actor errors from two neutral compare_events runs as an offline report."""
import argparse
from html import escape
from pathlib import Path
import re


def read(path):
    rows = {}
    row = None
    for line in path.read_text(encoding="utf-8").splitlines():
        if not line.strip():
            continue
        header = re.fullmatch(r"([A-Z]{2}\d+) tick (\d+) position difference [0-9.]+ m", line)
        if header and row is None:
            key = header[1], int(header[2])
            row = {}
            continue
        actor = re.fullmatch(r"  SSN (\d+) retail .* horizontal difference ([0-9.]+) m, native route .*", line)
        if actor and row is not None:
            ssn = int(actor[1])
            if ssn in row:
                raise ValueError(f"Repeated SSN {ssn}")
            angle = re.search(r" difference ([0-9.]+) degrees$", line)
            row[ssn] = (float(actor[2]), float(angle[1]) if angle else None)
            continue
        if row is not None and re.fullmatch(r"  event \d+ retail [01] native [01]( unsupported)?", line):
            continue
        summary = re.fullmatch(r"  (\d+) of (\d+) event states matched", line)
        if summary and row:
            value = (row, int(summary[1]), int(summary[2]))
            if rows.setdefault(key, value) != value:
                raise ValueError(f"Conflicting observations at {key}")
            row = None
            continue
        raise ValueError(f"Expected a complete neutral comparison with unique SSNs, got {line[:120]}")
    if row is not None or not rows or len({key[0] for key in rows}) != 1:
        raise ValueError("Supply one complete mission per report")
    return rows


def report(old, new):
    if old.keys() != new.keys():
        raise ValueError("Both runs must contain the same mission and ticks")
    actors = list(next(iter(new.values()))[0])
    peak = max(1, max(max(distance for distance, _ in row.values()) for series in (old, new) for row, _, _ in series.values()))
    title = escape(next(iter(new))[0]) + " route comparison"
    angles = any(angle is not None for row, _, _ in new.values() for _, angle in row.values())
    doc = [f"""<!doctype html><meta charset="utf-8"><title>{title}</title>
<style>
body{{max-width:1080px;margin:32px auto;padding:0 12px;font:15px Arial;color:#19232c;background:#fafaf8}}
h1{{font-size:24px}}table{{width:100%;border-collapse:collapse;font-variant-numeric:tabular-nums}}
th,td{{border-bottom:1px solid #bcc1bf;text-align:right;padding:6px}}
td{{min-width:90px}}tr:hover{{background:#edece5}}b,i{{display:block;height:7px;margin:3px 0}}
b,.old{{background:#a36630}}i,.new{{background:#186458}}span{{padding:3px 6px;color:white}}
div{{overflow:auto}}p{{line-height:1.6}}
</style><h1>{title}</h1>
<p>Horizontal separation from the original save in metres. Shorter bars indicate a closer match.
Each pair shows the <span class="old">earlier build</span> above the <span class="new">revised build</span>.
The longest scale is {peak:.3f} m. Hover over either bar for its exact value.</p>
<div><table><thead><tr><th>Tick</th><th>Seconds</th>"""]
    doc.extend(f"<th>SSN {ssn}</th>" for ssn in actors)
    if angles:
        doc.extend(f"<th>SSN {ssn}<br>Heading error</th>" for ssn in actors)
    doc.append("<th>Event matches</th></tr></thead><tbody>")
    for key in sorted(new):
        before, n0, total = old[key]
        after, n1, limit = new[key]
        if before.keys() != after.keys() or set(after) != set(actors) or total != limit:
            raise ValueError(f"Incompatible sets at {key}")
        doc.append(f"<tr><th>{key[1]}</th><td>{key[1]/62:.2f}</td>")
        for ssn in actors:
            a, b = before[ssn][0], after[ssn][0]
            doc.append(f'<td>{a:.3f} &nbsp; {b:.3f}<b title="Earlier {a:.3f} m" style="width:{100*a/peak:.3f}%"></b>'
                       f'<i title="Revised {b:.3f} m" style="width:{100*b/peak:.3f}%"></i></td>')
        if angles:
            for ssn in actors:
                angle = after[ssn][1]
                doc.append(f"<td>{angle:.2f}°</td>" if angle is not None else "<td>Unknown</td>")
        doc.append(f"<td>{n0} of {total}<br>{n1} of {total}</td></tr>")
    doc.append("</tbody></table></div><p>Elapsed time assumes 62 ticks per second. Identical repeated samples are counted once. Event matches compare saved flags only.</p>")
    if angles:
        doc.append("<p>Heading errors show the revised build’s difference from the original game in degrees.</p>")
    return "\n".join(doc)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("before", "after", "output"):
        parser.add_argument(name, type=Path)
    args = parser.parse_args()
    html = report(read(args.before), read(args.after))
    with args.output.open("x", encoding="utf-8") as target:
        target.write(html)
