"""Run native CPU profiling checks with an owned installation and compiled helpers."""
import argparse
import json
import os
from pathlib import Path
import subprocess
import tempfile
import sys
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

if __package__:
    from . import benchmark, extensions
    from .project import Project, DIST
else:
    import benchmark, extensions
    from project import Project, DIST


def verify(game, dist):
    # A synthetic single stall verifies nearest-rank percentiles, warmup
    # exclusion and that the low-FPS tail is retained in comparisons.
    raw = dict(skipped=0, warmed=0, result=0, health=100, unsupported=0,
               samples=[[1, 8, 1, 1, 2, 3, 100, 0, 1, 2, 3, 0, 1, 0]] * 99 + [[1, 98, 1, 1, 2, 3, 100, 0, 1, 2, 93, 0, 1, 0]])
    report = benchmark.summarize(raw, dict(frames=100))
    assert report["low1Fps"] == 10 and report["frameMs"]["p95"] == 10
    assert report["frameMs"]["max"] == 100 and report["slowest"][0]["frame"] == 100
    assert report["hotspots"][0]["stage"] == "render"
    assert report["passesMs"]["geometry"]["max"] == 93
    assert report["trace"][0]["passes"]["foreground"] == 1
    assert report["budgets"][1]["over"] == 1
    assert benchmark.frame_budget([21, 20, 21, 21, 20], 50)["longestRun"] == 2
    empty = benchmark.summarize(dict(skipped=10, warmed=0, result=1, health=100,
                                     unsupported=0, samples=[]), dict(frames=10))
    assert not empty["measured"] and empty["passesMs"]["water"] is None
    with tempfile.TemporaryDirectory() as folder:
        project = Project(game, Path(folder), "BH00", None, False)
        for args in (dict(frames=True), dict(width=1281), dict(height=179), dict(skip=-1),
                     dict(warmup=31), dict(frames=301), dict(start=2), dict(enhanced=1),
                     dict(skip=601), dict(other=True)):
            try:
                benchmark.run(project, dist, **args)
            except ValueError:
                continue
            raise AssertionError(f"Unexpected benchmark options accepted: {args}")
        for code, enhanced in (("BH00", False), ("TS01", True)):
            project.open(code)
            project.land = extensions.edit(project.land, {"water": 9 * 256, "cells": [[0, 0, 42, 1234]]})
            before = project.snapshot()
            result = benchmark.run(project, dist, width=320, height=180, frames=10, warmup=2,
                                   skip=1, enhanced=enhanced)
            assert result["measured"] == 10 and len(result["trace"]) == 10
            assert result["trace"][0]["seconds"] == .20 and result["trace"][-1]["seconds"] == .65
            assert result["code"] == code and result["health"] > 0
            assert result["landBytes"] == 24 and result["waterMetres"] == 9
            assert result["loadMs"]["total"] > 0 and result["geometry"]["instances"] > 0
            assert result["geometry"]["groups"] and result["low1Fps"] > 0
            assert all(stage["mean"] > 0 for stage in result["stagesMs"].values())
            assert abs(sum(s["percent"] for s in result["hotspots"]) - 100) < 1e-6
            for frame in result["trace"]:
                assert abs(sum(frame["passes"].values()) - frame["render"]) < 1e-6
                assert (frame["passes"]["occlusion"] > 0) == enhanced
                assert min(frame["passes"].values()) >= 0
            assert project.snapshot() == before and not list(Path(folder).iterdir())
            json.dumps(result, allow_nan=False)
            print(code, "enhanced" if enhanced else "classic", result["measured"], "frames passed")
        exe = dist / "editor" / ("benchmark.exe" if os.name == "nt" else "benchmark")
        proc = subprocess.run([exe, game, "missing.bms", "BH00", "1", "65535", "180", "10", "0",
                               "0", "0"], capture_output=True, timeout=10)
        assert proc.returncode == 1 and b"Invalid benchmark parameter" in proc.stderr


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("game", type=Path)
    parser.add_argument("--dist", type=Path, default=DIST)
    args = parser.parse_args()
    verify(args.game.resolve(), args.dist.resolve())
