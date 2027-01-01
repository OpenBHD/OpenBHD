"""Package one Vulkan client from the build output using a strict file list."""
import argparse
from pathlib import Path
from zipfile import ZIP_DEFLATED, ZipFile

ROOT = Path(__file__).resolve().parents[1]


def package(destination, platform):
    files = ["LICENSE", "CRASHES.md", "native/COOP.md", "native/AUDIO.md"]
    runtime = (["BHD64.exe", "SDL3.dll", "SDL3-LICENSE.txt"] if platform == "windows"
               else ["BHD64", "finishes.bin"])
    files.extend("dist/native/" + name for name in runtime)
    for name in files:
        source = ROOT / name
        if source.is_symlink() or not source.is_file() or not source.stat().st_size:
            raise ValueError(f"Missing or unsafe package input {name}")
    destination.mkdir(parents=True, exist_ok=True)
    archive = destination / f"OpenBHD-{platform.capitalize()}-x64.zip"
    with ZipFile(archive, "w", compression=ZIP_DEFLATED) as output:
        for name in files:
            output.write(ROOT / name, "OpenBHD/" + name)
    print(archive)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("destination", type=Path)
    parser.add_argument("--platform", choices=["windows", "linux"], required=True)
    args = parser.parse_args()
    package(args.destination, args.platform)
