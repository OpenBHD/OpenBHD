"""Bundle built tools, the client and local editor files without game data."""
from pathlib import Path
from zipfile import ZIP_STORED, ZipFile
import argparse
import html
import re
import unicodedata

ROOT = Path(__file__).resolve().parents[1]
SHARED = (
    "editor/__init__.py",
    "editor/debug.py", "editor/scene_edit.py", "editor/mods.py", "editor/mod_convert.py",
    "editor/SCENE.md", "editor/DEBUG.md", "editor/MODS.md",
    "editor/web/debug.js",
    "editor/web/debug.css",
    "editor/web/scene_edit.js",
    "editor/web/scene_edit.css",
    "editor/web/mods.js",
    "editor/web/mods.css",

    "editor/studio.py", "editor/authoring.py", "editor/ANIMATION.md", "editor/GUIDE.md",
    "editor/web/classic.css", "editor/web/appearance.js", "editor/web/appearance.css",
    "editor/web/studio.js",
    "editor/web/studio.css",
    "editor/web/animation.js",
    "editor/web/animation_math.js",
    "editor/web/animation.css",
    "editor/web/asset_import.js",
    "editor/web/asset_pbr.js",
    "editor/web/learn.js",
    "editor/web/learn.css",

    "editor/ASSETS.md", "editor/ENVIRONMENT.md",
    "editor/web/texture.js", "editor/web/assets.js",
    "editor/web/asset_mesh.js",
    "editor/web/assets.css",
    "editor/web/sound.js",
    "editor/web/sound.css",
    "editor/web/environment.js",
    "editor/web/environment.css",
    "editor/web/workspace.js",
    "editor/web/workspace.css",
    "editor/web/map.js",

    "LICENSE", "CRASHES.md", "native/AUDIO.md", "native/COOP.md", "native/pff.py", "native/items.inc", "native/actors.hpp",
    "editor/extensions.py", "editor/benchmark.py", "editor/web/preferences.js",
    "editor/web/terrain.js", "editor/web/terrain.css", "editor/web/benchmark.js",
    "editor/web/benchmark.css", "editor/web/cinematics.js", "editor/web/cinematics.css",
    "editor/editor.py", "editor/project.py", "editor/diagnostics.py", "editor/mission.py", "editor/mcp_server.py",
    "editor/README.md", "editor/MCP.md", "dist/native/BHD64.exe",
    "editor/web/index.html", "editor/web/style.css", "editor/web/app.js",
    "editor/web/find.js", "editor/web/titlebar.js", "editor/web/controls.js", "editor/web/view.js", "editor/web/surface.js", "editor/web/records.css", "editor/web/records.js",
)
START = """Install Python 3.10 or later. Keep this folder together.

On Windows, open Editor.cmd or drag the installed game folder onto it.
Keep SDL3.dll beside BHD64.exe when included. Vulkan builds need a current graphics driver.
On Linux, run sh editor.sh "/path/to/game". Native playtests need SDL 3.2 or newer. Use Wine for BHD64.exe.
If the folder picker is unavailable, pass the game folder on the command line.

The editor opens in your browser. Keep its terminal open. Ctrl+C stops it.
Projects are saved under BHD Missions in your home folder.

Read editor/GUIDE.md for a first mission, editor/README.md for controls and native/COOP.md for LAN play.
This development build still has incomplete campaign scripts and vehicle behavior.
"""


def check_labels():
    """Enforce the same text style for Windows and Linux releases."""
    for path in (*sorted((ROOT/"editor/web").glob("*")), *sorted((ROOT/"editor").glob("*.md"))):
        if path.suffix not in {".js", ".css", ".html", ".md"}:
            continue
        for i, line in enumerate(path.read_text(encoding="utf8").splitlines(), 1):
            text = re.sub(r"\\u([0-9a-fA-F]{4})", lambda m: chr(int(m[1], 16)), html.unescape(line))
            for c in text:
                if ord(c) > 127 and ("ARROW" in unicodedata.name(c, "") or
                                     0x1f000 <= ord(c) <= 0x1faff or 0x2700 <= ord(c) <= 0x27bf or
                                     ord(c) == 0xfe0f):
                    raise ValueError(f"{path.name}:{i} use a plain text label instead of U+{ord(c):04X}")


def package(out, windows):
    check_labels()
    ext = ".exe" if windows else ""
    name = "BHD-Editor-" + ("Windows" if windows else "Linux") + "-x64.zip"
    # Both archives carry the Windows client. Ignore stale DLLs in standalone builds.
    windows_files = ()
    if b"sdl3.dll\0" in (ROOT / "dist/native/BHD64.exe").read_bytes().lower():
        windows_files = ("dist/native/SDL3.dll", "dist/native/SDL3-LICENSE.txt")
        for path in windows_files:
            if not (ROOT / path).is_file():
                raise FileNotFoundError(f"Windows Vulkan build requires {path}")
    with ZipFile(out / name, "w", compression=ZIP_STORED) as zipfile:
        for path in (*SHARED, *windows_files, "dist/editor/preview"+ext, "dist/editor/trace"+ext, "dist/editor/benchmark"+ext, "dist/tools/mission_check"+ext):
            zipfile.write(ROOT / path, "BHD-Editor/" + path)
        zipfile.writestr("BHD-Editor/Start.txt", START)
        if windows:
            zipfile.writestr("BHD-Editor/Editor.cmd",
                             '@echo off\r\npy -3 -B "%~dp0editor\\editor.py" %*\r\nif errorlevel 1 pause\r\n')
        else:
            if (ROOT / "dist/native/BHD64").is_file():
                for item in ("BHD64", "finishes.bin"):
                    zipfile.write(ROOT / "dist/native" / item, "BHD-Editor/dist/native/" + item)
            zipfile.writestr("BHD-Editor/editor.sh",
                             '#!/bin/sh\nexec python3 -B "$(dirname "$0")/editor/editor.py" "$@"\n')
    print(out / name)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    parser.add_argument("--platform", choices=["windows", "linux", "both"], default="both")
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    if args.platform != "linux":
        package(args.output, True)
    if args.platform != "windows":
        package(args.output, False)
