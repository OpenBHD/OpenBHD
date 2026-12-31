"""Build and exercise BH19 with separate native participants on loopback TCP."""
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


def run(exe, game, players):
    with socket.socket() as probe:
        probe.bind(("127.0.0.1", 0))
        port = str(probe.getsockname()[1])
    processes = []
    try:
        for i in range(players):
            p = subprocess.Popen([exe, game, "host" if not i else "join", str(players), port],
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
    args = parser.parse_args()
    game = args.game.resolve()
    os.chdir(Path(__file__).resolve().parent)
    base = Path("../dist/native")
    base.mkdir(parents=True, exist_ok=True)
    source = game / "CampaignCoop/LAN/ccbh19.bms"
    print("BH19 source", source if source.exists() else game / "localres.pff", flush=True)
    with tempfile.TemporaryDirectory(dir=base) as folder:
        exe = build(Path(os.path.relpath(folder)))
        with ThreadPoolExecutor(max_workers=args.jobs) as pool:
            results = list(pool.map(lambda n: run(exe, game, n), (2, 3, 4)))
        print(f"{sum(results)} of 3 full co-op escorts passed")
        return int(not all(results))


if __name__ == "__main__":
    raise SystemExit(main())
