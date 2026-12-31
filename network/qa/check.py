"""Check the native browser's occupancy sequence during an isolated retail test."""
import argparse
from pathlib import Path


def transitions(lines):
    previous = None
    for line in lines:
        time, result = line.split(maxsplit=1)
        if result.strip() == "No matching sessions found.":
            players = 0
        else:
            fields = result.split(maxsplit=7)
            if (len(fields) != 8 or fields[0] != "127.0.0.1" or
                    fields[2:4] != ["ms", "Cooperative"] or fields[5:7] != ["of", "4"]):
                raise ValueError(f"Unexpected listing at {time}")
            players = int(fields[4])
            if not 1 <= players <= 4:
                raise ValueError(f"Invalid count at {time}")
        if players != previous:
            print(time, players if players else "absent")
            yield players
            previous = players


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", type=Path)
    parser.add_argument("--rejoin", action="store_true")
    args = parser.parse_args()
    actual = list(transitions(args.log.read_text().splitlines()))
    expected = [0, 1, 2, 1]
    if args.rejoin:
        expected.extend([2, 1])
    expected.append(0)
    if actual != expected:
        raise SystemExit(f"Expected {expected}, got {actual}. Check the client displays.")
    print("Discovery lifecycle passed. Confirm each spawn in the two clients.")
