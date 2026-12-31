"""Compare two isolated HUD builds using a fixed set of retail radar frames."""
import argparse
import csv
from pathlib import Path
import sys

from PIL import Image, ImageChops, ImageDraw

from review_openings import radar_error

CODES = [f"BH{i:02d}" for i in range(21) if i not in (5, 7, 9, 12)]
CODES += [f"TS{i:02d}" for i in range(1, 12)]


def inspect(before, after, reference):
    # A HUD-only change must leave every pixel outside the ring unchanged.
    # Include the N tab, whose placement can extend beyond the painted disc.
    with Image.open(before) as old, Image.open(after) as new:
        if old.size != (1024, 768) or new.size != old.size:
            raise ValueError(f"Expected 1024 by 768 for {before.name}")
        diff = ImageChops.difference(old.convert("RGB"), new.convert("RGB"))
        ImageDraw.Draw(diff).ellipse((807, 495, 1025, 713), fill=0)
        bounds = diff.getbbox()
        if bounds:
            raise ValueError(f"{before.name} changed outside radar at {bounds}")
    return radar_error(reference, before), radar_error(reference, after)


def compare(retail, before, after):
    report = csv.writer(sys.stdout, delimiter="\t", lineterminator="\n")
    report.writerow(("map", "before", "after", "change"))
    old = new = 0
    for code in CODES:
        name = f"{code}-opening.ppm"
        a, b = inspect(before / name, after / name, retail / f"{code}.png")
        old += a
        new += b
        report.writerow((code, f"{a:.3f}", f"{b:.3f}", f"{b-a:+.3f}"))
    n = len(CODES)
    report.writerow(("Mean", f"{old/n:.3f}", f"{new/n:.3f}", f"{(new-old)/n:+.3f}"))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("retail", type=Path)
    parser.add_argument("before", type=Path)
    parser.add_argument("after", type=Path)
    args = parser.parse_args()
    try:
        compare(args.retail, args.before, args.after)
    except (OSError, ValueError) as error:
        parser.error(str(error))
