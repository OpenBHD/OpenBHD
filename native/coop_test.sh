#!/bin/sh
set -eu
if [ "$#" -lt 1 ]; then
    echo 'Usage: sh native/coop_test.sh GAME [BH00 TS01 ...] [--jobs N]' >&2
    exit 2
fi
root=$(realpath "$1")
shift
cd "$(dirname "$0")"
mkdir -p ../dist/native
out=$(mktemp -d ../dist/native/coop.XXXXXXXX)
trap 'rm -f "$out"/*; rmdir "$out"' EXIT
flags='-std=c++17 -O1 -Wall -Wextra -pthread'
make -r -s -f check.mk -j "${BHD_TEST_JOBS:-3}" out="$out" CXXFLAGS="$flags" \
    "$out/scene.o" "$out/runtime.o" "$out/events.o" "$out/routes.o" \
    "$out/landscape.o" "$out/wac.o" "$out/world.o"
# shellcheck disable=SC2086
"${CXX:-g++}" $flags coop_tests.cpp "$out"/*.o -o "$out/coop"
python3 -B coop_matrix.py "$out/coop" "$root" "$@"
