"""Build and exercise BH08, BH18 and BH19 with separate native participants on loopback TCP."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import os
from pathlib import Path
import socket
import subprocess
import tempfile


def build(out):
    flags = "-std=c++17 -O1 -Wall -Wextra -pthread -ffp-contract=off"
    objects = [out / (unit + ".o") for unit in
               ("scene", "runtime", "events", "routes", "landscape", "wac", "world")]
    subprocess.run(["make", "-r", "-s", "-f", "check.mk", "-j", os.getenv("BHD_TEST_JOBS", "3"),
                    f"out={out}", f"CXXFLAGS={flags}", *objects], check=True)
    exe = out / "coop_mile"
    subprocess.run([os.getenv("CXX", "g++"), *flags.split(), "coop_mile.cpp",
                    *objects, "-o", exe], check=True)
    return exe


def run(exe, game, players, code="BH19"):
    with socket.socket() as probe:
        probe.bind(("127.0.0.1", 0))
        port = str(probe.getsockname()[1])
    processes = []
    try:
        for i in range(players):
            p = subprocess.Popen([exe, game, "host" if not i else "join", str(players), port, code],
                                 stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
            processes.append(p)
            if not i:
                first = p.stdout.readline()
                if first.strip() != "loading 0":
                    raise RuntimeError(f"Host failed: {first.strip()}")
        outputs = [p.communicate(timeout=600)[0].splitlines() for p in processes]
        final = [lines[-1] if lines else "(empty)" for lines in outputs]
        if len(set(final)) != 1 or any(p.returncode for p in processes):
            for lines in outputs:
                print("\n".join(lines[-3:]), flush=True)
            return False
        print(final[0], flush=True)
        return True
    finally:
        for p in processes:
            if p.poll() is None:
                p.kill()
            p.wait()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("game", type=Path)
    parser.add_argument("--jobs", type=int, choices=(1, 2, 3), default=1)
    parser.add_argument("--mission", choices=("BH08", "BH18", "BH19"))
    args = parser.parse_args()
    game = args.game.resolve()
    os.chdir(Path(__file__).resolve().parent)
    missions = (args.mission,) if args.mission else ("BH08", "BH18", "BH19")
    cases = [(n, code) for code in missions for n in (2, 3, 4)]
    for code in missions:
        source = game / f"CampaignCoop/LAN/cc{code.lower()}.bms"
        print(code, "source", source if source.exists() else game / "localres.pff", flush=True)
    with tempfile.TemporaryDirectory() as folder:
        exe = build(Path(folder))
        with ThreadPoolExecutor(max_workers=args.jobs) as pool:
            results = list(pool.map(lambda case: run(exe, game, *case), cases))
        print(f"{sum(results)} of {len(results)} full co-op sessions passed")
        return int(not all(results))


if __name__ == "__main__":
    raise SystemExit(main())
