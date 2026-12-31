#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
out=$(mktemp -d)
trap 'rm -f "$out/test"; rmdir "$out"' EXIT
# shellcheck disable=SC2046
"${CXX:-g++}" -std=c++17 -O2 -Wall -Wextra -Werror -I. tools/opengl_test.cpp \
    $(pkg-config --cflags --libs sdl3) -o "$out/test"
export SDL_VIDEODRIVER=offscreen SDL_AUDIODRIVER=dummy
timeout 45 "$out/test"
