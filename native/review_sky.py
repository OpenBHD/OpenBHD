"""Compare classic sky rendering against matched retail openings."""
from argparse import ArgumentParser
from pathlib import Path
import csv
import sys

from PIL import Image, ImageChops, ImageStat

from review_radar import CODES


def frame(path, mode):
    with Image.open(path) as src:
        if src.size != (1024, 768) or src.mode != mode:
            raise ValueError(f"Expected 1024 by 768 {mode} image at {path}")
        return src.crop((0, 0, 1024, 335))


def score(retail, before, after, code):
    mask = frame(after / f"{code}-sky.pgm", "L")
    histogram = mask.histogram()
    if sum(histogram[1:-1]):
        raise ValueError(f"{code} has a non-binary mask")
    if histogram[255] < 5000:
        return None
    reference = frame(retail / f"{code}.png", "RGB")

    def error(folder):
        candidate = frame(folder / f"{code}-opening.ppm", "RGB")
        diff = ImageChops.difference(reference, candidate)
        return sum(ImageStat.Stat(diff, mask).mean) / 3

    return histogram[255], error(before), error(after)


def compare(retail, before, after):
    report = csv.writer(sys.stdout, delimiter="\t", lineterminator="\n")
    report.writerow(("map", "pixels", "before", "after", "change"))
    old = new = n = 0
    for code in CODES:
        row = score(retail, before, after, code)
        if row is None:
            report.writerow((code, "<5000", "", "", ""))
            continue
        count, a, b = row
        n += 1
        old += a
        new += b
        report.writerow((code, count, f"{a:.2f}", f"{b:.2f}", f"{b-a:+.2f}"))
    if not n:
        raise ValueError("No frame has enough visible sky")
    report.writerow((f"Mean over {n} maps", "", f"{old/n:.2f}", f"{new/n:.2f}", f"{(new-old)/n:+.2f}"))


if __name__ == "__main__":
    parser = ArgumentParser(description=__doc__)
    parser.add_argument("retail", type=Path)
    parser.add_argument("before", type=Path)
    parser.add_argument("after", type=Path)
    args = parser.parse_args()
    try:
        compare(args.retail, args.before, args.after)
    except (OSError, ValueError) as error:
        parser.error(str(error))
