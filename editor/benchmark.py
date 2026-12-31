"""Profile an unsaved editor snapshot in a separate headless x64 process."""
import json
from math import ceil
import os
from pathlib import Path
import subprocess
from statistics import median, fmean
from tempfile import TemporaryDirectory


def statistics(values):
    ordered = sorted(values)
    if not ordered:
        return None

    def percentile(fraction):
        return ordered[ceil(len(ordered) * fraction) - 1]

    return dict(min=ordered[0], p05=percentile(.05), median=median(ordered),
                mean=fmean(ordered), p95=percentile(.95), p99=percentile(.99), max=ordered[-1])


PASSES = ("setup", "ground", "geometry", "occlusion", "water", "effects", "foreground")


def frame_budget(totals, fps):
    limit = 1000 / fps
    longest = streak = misses = 0
    for duration in totals:
        if duration > limit:
            misses += 1
            streak += 1
            longest = max(longest, streak)
        else:
            streak = 0
    return dict(fps=fps, limitMs=limit, over=misses, longestRun=longest)


def summarize(raw, options):
    trace = []
    for i, sample in enumerate(raw.pop("samples")):
        sim, render, hud, x, y, z, health, events, *passes = sample
        if len(passes) != len(PASSES) - 1:
            raise ValueError("Rebuild the benchmark helper to measure scene passes")
        passes.append(max(0, render - sum(passes)))
        tick = raw["skipped"] + raw["warmed"] + i + 1
        trace.append(dict(frame=i + 1, seconds=tick / 20, simulation=sim, render=render, hud=hud,
                          passes=dict(zip(PASSES, passes)), total=sim + render + hud,
                          position=[x, y, z], health=health, events=events))

    stages = {k: statistics([row[k] for row in trace]) for k in ("simulation", "render", "hud")}
    passes_ms = {k: statistics([row["passes"][k] for row in trace]) for k in PASSES}
    totals = [row["total"] for row in trace]
    frame = statistics(totals)
    raw["result"] = ("running", "blue_win", "red_win")[raw["result"]]
    if raw["result"] == "running" and not raw["health"]:
        raw["result"] = "dead"
    tips, stages_by_time = [], []
    if len(trace) < options["frames"]:
        tips.append("The session ended early. Shorten the lead-in or inspect the mission opening.")
    if raw["unsupported"]:
        tips.append("Some event rules are unsupported. Check the event trace before comparing missions.")
    fps = low = None
    if frame and frame["mean"] > 0:
        fps = 1000 / frame["mean"]
        # Use the mean duration of the slowest 1%, retaining every stall.
        slow = sorted(totals, reverse=True)[:ceil(len(totals) / 100)]
        low = 1000 / fmean(slow)
        for k, v in stages.items():
            stages_by_time.append(dict(stage=k, meanMs=v["mean"], percent=100 * v["mean"] / frame["mean"]))
        stages_by_time.sort(key=lambda row: -row["meanMs"])
        dominant = max(PASSES, key=lambda key: passes_ms[key]["mean"])
        tips.append({
            "setup": "Setup and shadows take the most drawing time. Compare Classic and Enhanced at the same start.",
            "ground": "Ground and sky take the most drawing time. Repeat at a lower resolution.",
            "geometry": "Models and grass take the most drawing time. Inspect nearby geometry below.",
            "occlusion": "Ambient occlusion takes the most drawing time. Compare at a lower resolution.",
            "water": "Water and reflections take the most drawing time. Compare a start facing away from water.",
            "effects": "Effects take the most drawing time. Inspect simultaneous fires and particle triggers.",
            "foreground": "Foreground and finish take the most drawing time. Compare another starting weapon.",
            "simulation": "Check active patrols, vehicle routes and simultaneous event triggers near the slowest tick.",
            "hud": "Compare the radar area with fewer nearby actors and markers in a working copy.",
        }[dominant if stages_by_time[0]["stage"] == "render" else stages_by_time[0]["stage"]])
        if len(totals) <= 100:
            tips.append("The 1% low uses one frame. Use more than 100 measured frames for a longer sample.")
    return dict(**raw, passesMs=passes_ms,
                budgets=[frame_budget(totals, fps) for fps in (30, 60, 90, 120, 144)],
                settings=options, step=.05, input="neutral", measured=len(trace),
                frameMs=frame, stagesMs=stages, meanFps=fps, low1Fps=low, hotspots=stages_by_time,
                slowest=sorted(trace, key=lambda x: -x["total"])[:5], advice=tips, trace=trace)


def run(project, dist, *, start=1, width=640, height=360, frames=60, warmup=5,
        enhanced=False, skip=0, **unknown):
    if unknown:
        raise ValueError("Unknown benchmark option")
    if type(enhanced) is not bool:
        raise ValueError("Enhanced must be true or false")
    for name, n, lo, hi in (("Start", start, 1, 4), ("Width", width, 320, 1280),
                            ("Height", height, 180, 720), ("Frames", frames, 10, 300),
                            ("Warmup", warmup, 0, 30), ("Skip", skip, 0, 600)):
        if type(n) is not int or not lo <= n <= hi:
            raise ValueError(f"{name} must be an integer from {lo} to {hi}")
    options = dict(start=start, width=width, height=height, frames=frames, warmup=warmup,
                   enhanced=enhanced, skip=skip)
    exe = Path(dist).resolve() / "editor" / ("benchmark.exe" if os.name == "nt" else "benchmark")
    if not exe.is_file():
        raise ValueError("Build the editor benchmark helper first")
    with TemporaryDirectory(prefix="bhd-benchmark-") as folder:
        path = Path(folder) / "benchmark.bms"
        with project.lock:
            if start > sum(o.type == 6001 for o in project.m.objects):
                raise ValueError("This map does not have the selected player start")
            code, revision = project.code, project.revision
            project.write(path)
        command = [exe, project.root, path, code, start, width, height, frames, warmup, int(enhanced), skip]
        try:
            proc = subprocess.run(list(map(str, command)), capture_output=True, stdin=subprocess.DEVNULL,
                                  cwd=folder, timeout=90)
        except subprocess.TimeoutExpired:
            raise ValueError("Benchmark exceeded 90 seconds. Reduce frame count or resolution.") from None
        if proc.returncode:
            raise ValueError("Benchmark failed. Check mission files, terrain and installed assets.")
        result = summarize(json.loads(proc.stdout), options)
        for group in result["geometry"]["groups"]:
            group["name"] = project.names.get(group["type"], f"Item {group['type']}")
        return dict(code=code, revision=revision, **result)
