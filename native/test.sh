#!/bin/sh
set -eu
if [ "$#" -gt 0 ]; then set -- "$(realpath "$1")"; fi
cd "$(dirname "$0")"
mkdir -p ../dist/native
out=$(mktemp -d ../dist/native/test.XXXXXXXX)
trap 'rm -f "$out"/*; rmdir "$out"' EXIT
make -r -s -f check.mk -j "${BHD_TEST_JOBS:-3}" out="$out"
if [ "$#" -gt 0 ]; then
    python3 -B check.py "$out/check" "$1"
fi
python3 -B tools/test_mission_check.py "$out/mission_check" "$@"
"$out/tests" "$@"
for name in $(sed -n 's/^units := //p' check.mk) checkpoint scene; do
    "$out/$name" "$@"
done
if [ "$#" -gt 0 ] && [ -f "$1/EXP1.PFF" ]; then
    (cd "$out" && python3 -B ../../../weapons/finishes.py)
    "${CXX:-g++}" -std=c++17 -pthread -O2 -Wall -Wextra weapon_finish_tests.cpp runtime.cpp world.cpp -o "$out/weapon_finish"
    BHD_FINISH_ATLAS="$out/finishes.bin" "$out/weapon_finish" "$1"
fi
