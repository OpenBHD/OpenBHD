"""Check measured script coverage against native/test.sh output."""
import argparse
from pathlib import Path
import re


def counts(text, pattern):
    result = {}
    for code, value in re.findall(pattern, text, re.MULTILINE):
        if code in result:
            raise ValueError(f"Duplicate entry for {code}")
        result[code] = int(value)
    return result


def percentage(total, skipped):
    if not 0 <= skipped <= total:
        raise ValueError("More items skipped than loaded")
    return f"{100 * (total - skipped) / total:.1f}%" if total else "N/A"


def updated(table, log):
    row = re.compile(r"^\| ((?:BH|TS)\d\d) \| ([^|]+) \| [^|]+ \| [^|]+ \| [^|]+ \| ([^|]+) \|$", re.M)
    codes = [m[1] for m in row.finditer(table)]
    if len(codes) != 28 or len(set(codes)) != 28:
        raise ValueError("Expected 28 distinct mission rows in TODO.md")
    bms = counts(log, r"^(\w{4}) fired \d+ unsupported (\d+)$")
    wac = counts(log, r"^(\w{4}) WAC firings \d+, disabled blocks (\d+)$")
    rules = counts(log, r"^(\w{4}) BMS rules (\d+)$")
    blocks = counts(log, r"^(\w{4}) WAC blocks (\d+)$")
    for data in (bms, wac, rules, blocks):
        if set(data) != set(codes):
            raise ValueError(f"Unexpected or missing mission rows {sorted(set(codes) ^ set(data))}")

    def mission(m):
        code, title, task = m.groups()
        coverage = percentage(rules[code], bms[code])
        return f"| {code} | {title} | {coverage} | {bms[code]} | {wac[code]} | {task} |"

    table = row.sub(mission, table)
    for label, totals, skipped in (("BMS rules accepted", rules, bms), ("WAC blocks enabled", blocks, wac)):
        total, missing = sum(totals.values()), sum(skipped.values())
        text = f"| {label} | {total - missing:,} of {total:,} | {percentage(total, missing)} |"
        table, n = re.subn(r"^\| " + label + r" \|.*$", text, table, flags=re.M)
        if n != 1:
            raise ValueError(f"Expected one summary row for {label}")
    return table


def check(table, log):
    if updated(table, log) != table:
        raise ValueError("Script counts changed. Review the log before using --update.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", type=Path)
    parser.add_argument("--update", action="store_true", help="rewrite only script counts and percentages")
    args = parser.parse_args()
    path = Path(__file__).resolve().parents[1] / "TODO.md"
    try:
        table = path.read_text(encoding="utf-8")
        log = args.log.read_text(encoding="utf-8")
        if args.update:
            table = updated(table, log)
            path.write_text(table, encoding="utf-8")
        check(table, log)
        print("Verified script coverage for all 28 maps")
    except (ValueError, OSError) as error:
        parser.error(str(error))
