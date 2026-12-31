"""Exercise native competitive matches with separate loopback clients."""
import argparse
from concurrent.futures import ThreadPoolExecutor
from contextlib import ExitStack
from pathlib import Path
import socket
import subprocess

from pff import files


def run(case):
    program, root, mode, count, name = case
    title = f"{mode} {count} {name or 'range'}"
    with socket.socket() as probe:
        probe.bind(("127.0.0.1", 0))
        port = str(probe.getsockname()[1])
    try:
        with ExitStack() as stack:
            def start(*args):
                p = stack.enter_context(subprocess.Popen(
                    [program, root, *args], stdout=subprocess.PIPE,
                    stderr=subprocess.STDOUT, text=True))
                stack.callback(p.kill)
                return p

            flags = ["--arena", name] if name else []
            host = start("host", "BH00", str(count), port, "--mode", mode, "--frag-limit", "2", *flags)
            line = host.stdout.readline().strip()
            if line != "loading 0":
                raise RuntimeError(line)
            clients = [host] + [start("join", "127.0.0.1", port) for _ in range(count - 1)]
            results = set()
            for client in clients:
                lines = client.communicate(timeout=90)[0].splitlines()
                if client.returncode or not lines:
                    raise RuntimeError(lines)
                results.add(lines[-1])
            expected = f"{name} {count} 90 " if name else f"arena {1 if mode == 'dm' else 2} {count} 1 2 2"
            if len(results) != 1 or not results.pop().startswith(expected):
                raise RuntimeError("Peer result mismatch")
            return True, title
    except (RuntimeError, subprocess.TimeoutExpired) as ex:
        return False, f"{title} failed {ex}"


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("program", type=Path)
    parser.add_argument("game", type=Path)
    parser.add_argument("--jobs", type=int, default=2)
    args = parser.parse_args()
    program, root = args.program.resolve(), args.game.resolve()
    cases = [(program, root, "dm", n, "") for n in (2, 3, 4)]
    cases.append((program, root, "tdm", 4, ""))
    for archive in ("localres.pff", "EXP1.PFF"):
        for key, _, _ in files(root / archive):
            if key.endswith(".bms") and key.startswith(("dm", "tdm")):
                cases.append((program, root, "tdm" if key.startswith("tdm") else "dm", 4, key[:-4]))
    passed = 0
    with ThreadPoolExecutor(max_workers=args.jobs) as pool:
        for ok, text in pool.map(run, cases):
            print(text, flush=True)
            passed += ok
    print(f"{passed} of {len(cases)} sessions passed")
    raise SystemExit(int(passed != len(cases)))
