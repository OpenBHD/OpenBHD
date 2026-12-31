#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
out=dist/site
mkdir -p "$out"
cp site/index.html site/docs.html site/style.css .github/branding/avatar.jpg .github/branding/preview.jpg screenshots/campaigns.webp screenshots/editor.webp "$out/"
python3 -B site/check.py "$out"
