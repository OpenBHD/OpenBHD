#!/bin/sh
# First run BHD_VULKAN=1 sh native/build_linux.sh from the checkout root.
# Pairs show CPU on the left and Vulkan on the right. No desktop window or audio.
set -eu
if [ "$#" -lt 3 ]; then
    echo "Usage: sh native/tools/vulkan_compare.sh GAME OUT [--enhanced] [--night] [--require-direct] [--size W H] [--frames N] [--zoom FACTOR] [--max-mae VALUE | --timing-only] CODE..." >&2
    exit 2
fi
game=$(realpath "$1")
mkdir -p "$2"
out=$(realpath "$2")
shift 2
cd "$(dirname "$0")/.."
renderer=${OPENBHD_RENDERER:-../../OpenBHD-Renderer}
obj=../dist/native/linux-objects
if [ ! -f "$obj/scene.o" ] || [ ! -s ../dist/native/finishes.bin ]; then
    echo "Run BHD_VULKAN=1 sh native/build_linux.sh first." >&2
    exit 2
fi
tmp=$(mktemp -d)
trap 'rm -f "$tmp/finishes.bin" "$tmp/obhd_spirv.hpp" "$tmp/compare"; rmdir "$tmp"' EXIT
sh "$renderer/tools/native_shaders.sh" "$tmp" >&2
# shellcheck disable=SC2046
"${CXX:-g++}" -std=c++17 -O2 -Wall -Wextra -pthread -ffp-contract=off -DBHD_VULKAN \
    -I. -I"$tmp" -I"$renderer/src/native" tools/vulkan_compare.cpp \
    "$renderer/src/native/geometry.cpp" "$obj"/*.o $(pkg-config --cflags --libs sdl3) -o "$tmp/compare"
cp ../dist/native/finishes.bin "$tmp/finishes.bin"
export BHD_MUTE=1
export SDL_VIDEODRIVER=offscreen SDL_AUDIODRIVER=dummy
"$tmp/compare" "$game" "$out" "$@"
