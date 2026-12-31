"""Install verified Windows x64 SDL and glslang development files under dist."""
import hashlib
from pathlib import Path
import shutil
from tempfile import TemporaryDirectory
from urllib.request import urlopen
from zipfile import ZipFile

DEST = Path(__file__).resolve().parents[1] / "dist" / "vulkan-msvc"
SDL = "https://github.com/libsdl-org/SDL/releases/download/release-3.4.22/SDL3-devel-3.4.22-VC.zip"
GLSLANG = ("https://github.com/KhronosGroup/glslang/releases/download/"
           "16.7.0/glslang-16.7.0-windows-x86_64-release.zip")


def extract(url, digest, output, prefixes):
    archive = output / "download.zip"
    with urlopen(url, timeout=60) as response, archive.open("wb") as target:
        shutil.copyfileobj(response, target)
    if hashlib.sha256(archive.read_bytes()).hexdigest() != digest:
        raise ValueError(f"Checksum mismatch for {url}")
    with ZipFile(archive) as source:
        for name in source.namelist():
            if name.startswith(prefixes):
                source.extract(name, output)
    archive.unlink()


def install():
    if DEST.exists():
        raise SystemExit(f"Refusing to replace {DEST}")
    DEST.parent.mkdir(parents=True, exist_ok=True)
    with TemporaryDirectory(dir=DEST.parent) as tmp:
        output = Path(tmp) / "sdk"
        output.mkdir()
        extract(SDL, "8e2abf2c6a0d91593b1cc9af6da5368f916da7fc8defae1bb1921247ba30954b",
                output, ("SDL3-3.4.22/include/", "SDL3-3.4.22/lib/x64/", "SDL3-3.4.22/LICENSE.txt"))
        (output / "SDL3-3.4.22").rename(output / "SDL3")
        extract(GLSLANG, "33ac52645145fe2f31f4d7bd451d9b5b8843a38d43efb8945aab49cc9fe28ae1",
                output, ("bin/glslang.exe",))
        output.rename(DEST)
    print(f"Installed development files in {DEST}")


if __name__ == "__main__":
    install()
