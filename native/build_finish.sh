#!/bin/sh
set -eu
src=$(CDPATH='' cd -- "$(dirname "$0")" && pwd)
mkdir -p "$1"
cd "$1"
"${PYTHON:-python3}" -B "$src/../weapons/finishes.py"
"${MINGW_WINDRES:-x86_64-w64-mingw32-windres}" "$src/weapon_finish.rc" -I . -O coff -o weapon_finish.o
