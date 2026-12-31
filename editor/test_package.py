"""Run the editor tests on unpacked Linux release files with no source fallback."""
from pathlib import Path
from tempfile import TemporaryDirectory
from zipfile import ZipFile
import argparse
import os
import shutil
import subprocess
import sys


def verify(game, bundles, captures):
    captures.mkdir(parents=True, exist_ok=True)
    with TemporaryDirectory() as scratch:
        root = Path(scratch)
        for platform in ("Windows", "Linux"):
            path = bundles / f"BHD-Editor-{platform}-x64.zip"
            with ZipFile(path) as package:
                bad = package.testzip()
                if bad:
                    raise ValueError(f"CRC failed for {bad}")
                files = package.namelist()
                if len(files) != len(set(files)):
                    raise ValueError(f"Duplicate file in {path}")
                print(path.name, len(files), "files verified", flush=True)
                if platform == "Linux":
                    package.extractall(root)
                    for entry in package.infolist():
                        if entry.external_attr >> 16 & 0o111 and not entry.is_dir():
                            (root / entry.filename).chmod(0o755)
        work = root / "BHD-Editor" / "editor"
        for name in ("browser", "mcp", "mods", "texture", "ground", "profiler", "authoring"):
            shutil.copyfile(Path(__file__).with_name(f"test_{name}.py"), work / f"test_{name}.py")
        env = dict(os.environ, BHD_TEST_GAME=str(game))
        env.pop("PYTHONPATH", None)

        def run(*args):
            subprocess.run([sys.executable, "-B", *args], cwd=work, env=env,
                           stdin=subprocess.DEVNULL, check=True, timeout=300)

        run("editor.py", game, "--workspace", root / "workspace", "--mcp", "--no-browser")
        run("test_browser.py", game, captures / "Packaged.png", "--width", "1366", "--height", "768")
        run("test_ground.py")
        run("test_texture.py", game, captures / "Paint.png")
        run("test_authoring.py", game, captures)
        run("test_profiler.py", game, captures)
        run("test_mods.py", game, root)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("game", "bundles", "captures"):
        parser.add_argument(name, type=Path)
    args = parser.parse_args()
    verify(args.game.resolve(), args.bundles.resolve(), args.captures.resolve())
