"""Run separate native co-op processes using loopback TCP and compare final state."""
import argparse
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import socket
import subprocess
from pff import missions


def run(case):
    program, root, code, count, fixture = case
    with socket.socket() as probe:
        probe.bind(("127.0.0.1", 0))
        port = str(probe.getsockname()[1])
    processes = []
    try:
        def launch(*args):
            options = [fixture] if fixture else []
            p = subprocess.Popen([program, root, *args, port, *options], stdout=subprocess.PIPE,
                                 stderr=subprocess.STDOUT, text=True)
            processes.append(p)
            return p

        host = launch("host", code, str(count))
        first = host.stdout.readline()
        if first.strip() != "loading 0":
            raise RuntimeError(first.strip())
        for _ in range(count - 1):
            launch("join", "127.0.0.1")
        rows = []
        timeout = {"--alley": 900, "--kharq": 900, "--rescue": 420, "--valiant": 420}.get(fixture, 90)
        for process in processes:
            output = process.communicate(timeout=timeout)[0]
            if process.returncode:
                raise RuntimeError(output.strip())
            rows.append(output.splitlines()[-1])
        prefix = "casualty " if fixture else f"{code} {count} 90 "
        if fixture in ("--closing", "--closing-legacy"):
            prefix = f"closing {count} 50 2"
        if fixture == "--ambush":
            prefix = f"ambush {count} "
        if fixture in ("--kharq", "--alley"):
            prefix = f"{fixture[2:]} {count} win "
        if fixture == "--landing":
            prefix = f"landing {count} "
        if fixture in ("--rescue", "--valiant"):
            prefix = f"{fixture[2:]} {count} "
        if len(set(rows)) != 1 or not rows[0].startswith(prefix):
            raise RuntimeError(str(rows))
        if fixture in ("--kharq", "--alley"):
            if " events " not in rows[0]:
                raise RuntimeError("Incomplete campaign report")
            return True, rows[0]
        if fixture in ("--rescue", "--valiant"):
            if " pickup " not in rows[0] or " events " not in rows[0]:
                raise RuntimeError("Incomplete rescue report")
            return True, rows[0]
        return True, f"{fixture or code} {count} passed"
    except (RuntimeError, subprocess.TimeoutExpired) as exc:
        return False, f"{fixture or code} {count} failed {exc}"
    finally:
        for p in processes:
            if p.poll() is None:
                p.kill()
            p.wait()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("program", type=Path)
    parser.add_argument("game", type=Path)
    parser.add_argument("codes", nargs="*")
    parser.add_argument("--jobs", type=int, default=1)
    args = parser.parse_args()
    codes = args.codes or [("TS" if name.startswith("ts") else "BH") + name[6:8]
                           for name, _ in missions(args.game)]
    cases = [(args.program.resolve(), args.game.resolve(), code, count, None)
             for code in codes for count in range(2, 5)]
    cases.extend((args.program.resolve(), args.game.resolve(), "BH00", 2, rule)
                 for rule in ("--casualty-off", "--casualty-on"))
    cases.extend((args.program.resolve(), args.game.resolve(), "BH00", count, mode)
                 for mode in ("--closing", "--closing-legacy") for count in range(2, 5))
    if "BH17" in codes and (args.game / "CampaignCoop/LAN/ccbh17.bms").is_file():
        cases.extend((args.program.resolve(), args.game.resolve(), "BH17", count, "--valiant")
                     for count in range(2, 5))
    if "BH04" in codes and (args.game / "CampaignCoop/LAN/ccbh04.bms").is_file():
        cases.extend((args.program.resolve(), args.game.resolve(), "BH04", count, "--alley")
                     for count in range(2, 5))
    if "TS06" in codes and (args.game / "CampaignCoop/LAN/ccts06.bms").is_file():
        cases.extend((args.program.resolve(), args.game.resolve(), "TS06", count, "--kharq")
                     for count in range(2, 5))
    if "TS04" in codes:
        cases.extend((args.program.resolve(), args.game.resolve(), "TS04", count, "--ambush")
                     for count in range(2, 5))
        cases.extend((args.program.resolve(), args.game.resolve(), "TS04", count, "--landing")
                     for count in range(2, 5))
        if (args.game / "CampaignCoop/LAN/ccts04.bms").is_file():
            cases.extend((args.program.resolve(), args.game.resolve(), "TS04", count, "--rescue")
                         for count in range(2, 5))
    passed = 0
    with ThreadPoolExecutor(max_workers=args.jobs) as pool:
        for ok, text in pool.map(run, cases):
            print(text, flush=True)
            passed += ok
    print(f"{passed} of {len(cases)} sessions passed")
    return int(passed != len(cases))


if __name__ == "__main__":
    raise SystemExit(main())
