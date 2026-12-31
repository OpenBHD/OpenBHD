"""Inspect Git index blobs, optionally comparing them to local game files."""
import argparse
import hashlib
from pathlib import Path
import re
import subprocess
import sys

def git(*args):
    return subprocess.check_output(["git", *args])

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--game", type=Path)
args = parser.parse_args()
allowed = {
    ".github/branding/avatar.jpg": b"\xff\xd8",
    ".github/branding/preview.jpg": b"\xff\xd8",
    "screenshots/editor.webp": b"RIFF",
    "screenshots/campaigns.webp": b"RIFF",
    "weapons/finishes.png": b"\x89PNG",
}
blocked = re.compile(rb"gh[pousr]_[a-zA-Z0-9]{30,}|github_pat_[\w]{40,}|-----BEGIN [A-Z ]*PRIVATE KEY-----|git\.quad4\.io|/run/user/\d+/|/home/user[0-9]+/")
types = set("py cmd cpp hpp inl inc rc rsp h c sh html css js mjs md yml yaml mk txt gitattributes gitignore dockerignore json toml glsl vert frag comp ps1 bat".split())
errors = []
index = {}
for entry in git("ls-files", "-sz").split(b"\0"):
    if not entry:
        continue
    fields, raw = entry.split(b"\t", 1)
    mode, sha, stage = fields.split()
    path = raw.decode()
    if mode not in (b"100644", b"100755") or stage != b"0":
        errors.append(path)
        continue
    data = git("cat-file", "blob", sha)
    index.setdefault(len(data), {})[hashlib.sha256(data).digest()] = path
    if path in allowed:
        if not data.startswith(allowed[path]) or len(data) > 8_000_000:
            errors.append(path)
        continue
    if path.rsplit(".", 1)[-1] not in types and Path(path).name not in {"LICENSE","CODEOWNERS","Dockerfile","Dockerfile.build","Makefile"}:
        errors.append(path)
    try:
        data.decode("utf8")
    except UnicodeError:
        errors.append(path)
    if b"\0" in data or blocked.search(data) or len(data) > 2_000_000:
        errors.append(path)

if args.game:
    sys.path.insert(0, str(Path.cwd()))
    from native.pff import files
    count = 0
    for archive in args.game.iterdir():
        if archive.suffix.lower() != ".pff" or archive.name.lower() == "_files.pff":  # Directory only
            continue
        with archive.open("rb") as stream:
            for _, offset, size in files(archive):
                count += 1
                if size in index and size:
                    stream.seek(offset)
                    match = index[size].get(hashlib.sha256(stream.read(size)).digest())
                    if match:
                        errors.append(match)
    if not count:
        sys.exit("No PFF entries found")
    print(f"Compared against {count} archive entries")
if errors:
    sys.exit("Review staged files: " + ", ".join(sorted(set(errors))))
print("Index checks passed")
