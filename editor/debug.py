"""Single private, persistent simulation per open editor. No remote debug socket."""
import atexit
import os
from pathlib import Path
import subprocess
import tempfile
import threading

if __package__:
    from .diagnostics import png, timeline
    from .extensions import integer
else:
    from diagnostics import png, timeline
    from extensions import integer

OPS = {"debug_start", "debug_step", "debug_capture", "debug_stop"}
PHASE = {"x": "unsupported", "0": "waiting", "1": "pending", "2": "fired"}


def predicate(row):
    flags, kind, test, target, n, point, _, _ = row
    text = f"Condition {kind}.{test} ({target}, {n}, {point})"
    if kind == 3:
        text = f"Event {target} fired"
    elif kind == 4 and 1 <= test <= 5:
        op = ("=", "<", ">", "<=", ">=")[test-1]
        text = f"Variable {target} {op} {n}"
    elif kind == 7 and test == 36:
        text = f"Outside mission boundary for {target} s"
    elif kind == 7 and test == 37:
        text = f"Satchel in area {target}"
    elif kind in (1, 2):
        who = ("Group " if kind == 1 else "SSN ") + str(target)
        checks = {1: f"sees group {n}", 2: f"targets group {n}", 4: "dead", 5: "has a survivor",
                  6: f"lost at least {n} " + ("members" if kind == 1 else "HP"),
                  7: f"visited route {n} point {point}", 9: "all alive", 10: f"in area {n}",
                  12: ("survivors" if kind == 1 else "health") + f" >= {n}",
                  13: f"hit group {n}", 16: f"sees SSN {n}", 17: f"hit SSN {n}"}
        if test in checks:
            text = who + " " + checks[test]
    return ("NOT " if flags & 1 else "") + text


def action(row):
    _, kind, test, target, n, *_ = row
    if kind in (17, 25) and not test:
        who = "group" if kind == 17 else "SSN"
        return f"Move {who} {target} to group {n}"
    if kind in (1, 19):
        who = "group" if kind == 1 else "SSN"
        return f"Send {who} {target} to route {n}" if n else f"Clear route for {who} {target}"
    if kind == 5 and 1 <= test <= 5:
        op = ("=", "+=", "-=", "+=", "-=")[test-1]
        return f"Variable {target} {op} {n if test < 4 else 1}"
    if kind == 3 and test in (29, 30):
        return f"Group {target} " + ("combat" if test == 29 else "patrol") + f" speed {n}"
    if kind == 40:
        return "Show waypoints" if target else "Hide waypoints"
    return {7: f"Dialogue {target}", 8: "Blue wins", 9: "Red wins", 14: f"Complete objective {target}",
            15: f"Fail objective {target}", 27: f"Effect {target}", 34: f"Reset event {target}",
            35: ("Show" if n else "Hide") + f" objective {target}",
            36: ("Show" if n else "Hide") + f" loss condition {target}"}.get(
                kind, f"Action {kind}.{test} ({target}, {n})")


def explain(event, index, phase, sampled, due, tests):
    predicates = []
    for i, row in enumerate(event.triggers[:128]):
        join = "" if not i else "OR" if event.triggers[i-1][0] & 2 else "AND"
        passed = tests[i] == "1" if i < len(tests) and tests != "-" else None
        predicates.append(dict(join=join, label=predicate(row), passed=passed, raw=row))
    return dict(index=index, state=phase, checked=int(sampled)/20 if int(sampled) >= 0 else None,
                delay=event.delay/4194304, due=float(due) if phase == "pending" and float(due) >= 0 else None,
                predicates=predicates, actions=[action(r) for r in event.actions[:128]],
                omitted=max(0, len(event.triggers)-128)+max(0, len(event.actions)-128))


class Debugger:
    def __init__(self, p, dist, start):
        self.revision, self.code, self.start = p.revision, p.code, start
        self.tmp = tempfile.TemporaryDirectory(prefix="bhd-debug-")
        self.proc = self.timer = None
        self.lock = threading.RLock()
        try:
            bms = Path(self.tmp.name) / "session.bms"
            p.write(bms)
            exe = dist / "editor" / ("trace.exe" if os.name == "nt" else "trace")
            if not exe.is_file():
                raise ValueError("Build the editor trace helper first")
            self.proc = subprocess.Popen([str(exe.resolve()), str(p.root), str(bms), p.code,
                                          str(start), "0", "0", "debug"], cwd=self.tmp.name,
                                         stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                         stderr=subprocess.DEVNULL)
            atexit.register(self.close)
        except Exception:
            self.close()
            raise

    def close(self):
        with self.lock:
            if self.timer:
                self.timer.cancel()
            if self.proc:
                if self.proc.poll() is None:
                    self.proc.kill()
                self.proc.wait()
                self.proc.stdin.close()
                self.proc.stdout.close()
                self.proc = None
            self.tmp.cleanup()
            atexit.unregister(self.close)

    def request(self, ticks, ssn=0, event=-1, breakpoint=-1):
        with self.lock:
            proc = self.proc
            if not proc:
                raise ValueError("Debug session expired. Restart the simulation.")
            if self.timer:
                self.timer.cancel()
            # Killing the child unblocks a pipe read on both Windows and Linux.
            deadline = threading.Timer(45, proc.kill)
            deadline.daemon = True
            deadline.start()
            try:
                proc.stdin.write(f"{ticks} {ssn} {event} {breakpoint}\n".encode("ascii"))
                proc.stdin.flush()
                if ticks == -1:
                    return png(proc.stdout.read(960*540*4))
                line = proc.stdout.readline(131072)
                detail = proc.stdout.readline(131072)
                if not line.endswith(b"\n") or not detail.endswith(b"\n"):
                    raise ValueError("Debug helper stopped. Check the mission and rebuild trace.")
                return timeline(line)["samples"][-1], detail.decode("ascii").split()
            except Exception:
                self.close()
                raise
            finally:
                deadline.cancel()
                if self.proc:
                    self.timer = threading.Timer(300, self.close)
                    self.timer.daemon = True
                    self.timer.start()

    def step(self, p, ticks=1, ssn=None, event=None, breakpoint=None):
        ticks = integer(ticks, 0, 600)
        events = p.m.events
        if ssn is not None:
            p.find(integer(ssn, 1, 65535))
        if breakpoint is not None:
            integer(breakpoint, 0, len(events)-1)
        if event is not None:
            integer(event, 0, len(events)-1)
        row, detail = self.request(ticks, ssn or 0, event if event is not None else -1,
                                   breakpoint if breakpoint is not None else -1)
        tick, hit, ended, hp, omitted, sampled, due, tests, flags, *changes = detail
        states = [PHASE[c] for c in flags[1:]]
        if ssn:
            row["watched"].update(ssn=ssn, health=int(hp) if int(hp) >= 0 else None)
        log = []
        for entry in changes:
            t, i = map(int, entry.split(":"))
            effects = [action(a) for a in events[i].actions[:10]]
            log.append(dict(seconds=t/20, event=i, actions=effects))
        return dict(**row, tick=int(tick), start=self.start, code=self.code, revision=self.revision,
                    breakpoint=breakpoint if hit == "1" else None, ended=ended == "1" or int(tick) >= 72000,
                    log=log, omitted=int(omitted), states=states, input="neutral",
                    event=explain(events[event], event, states[event], sampled, due, tests)
                    if event is not None else None)


def dispatch(p, dist, op, args):
    if op not in OPS:
        raise ValueError("Unknown debugger operation")
    allowed = {"debug_start": {"start"}, "debug_step": {"ticks", "ssn", "breakpoint", "event"}}
    if set(args) - allowed.get(op, set()):
        raise ValueError("Unexpected debugger arguments")
    session = getattr(p, "_debugger", None)
    if op in ("debug_stop", "debug_start"):
        if session:
            session.close()
            p._debugger = None
        if op == "debug_stop":
            return {"stopped": True}
        start = integer(args.get("start", 1), 1, min(p.inspect()["starts"], 4))
        p._debugger = Debugger(p, dist, start)
        return p._debugger.step(p, 0)
    if not session:
        raise ValueError("Start a debug session first")
    if session.revision != p.revision:
        session.close()
        p._debugger = None
        raise ValueError("The mission changed. Restart the debug session.")
    if op == "debug_capture":
        return session.request(-1)
    return session.step(p, **args)
