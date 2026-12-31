#!/bin/sh
set -eu
cd "$(dirname "$0")/.."

cxx=${CXX:-g++}
case ${BHD_BUILD:-release} in
    release) flags='-O2 -DNDEBUG' ;;
    debug)   flags='-Og -g -fno-omit-frame-pointer' ;;
    *) echo 'BHD_BUILD must be release or debug' >&2; exit 2 ;;
esac
target=$("$cxx" -dumpmachine)
case "$target" in
    *mingw*) ext=.exe; link='-static -s -municode -Wl,--dynamicbase,--high-entropy-va,--nxcompat'; libs='-lgdi32 -lwinmm' ;;
    *)       ext=; link=''; libs='' ;;
esac
mkdir -p dist/editor dist/tools
tmp=$(mktemp -d dist/editor/build.XXXXXXXX)
trap 'rm -f "$tmp"/*.o; rmdir "$tmp"' EXIT

# Compile shared map and world readers once. Keep objects independent of
# the sanitizer build in native/check.mk, even when the output folders match.
for source in editor/preview editor/benchmark editor/trace native/scene native/runtime native/world native/tools/mission_check \
              native/events native/routes native/wac native/landscape; do
    # shellcheck disable=SC2086
    "$cxx" -std=c++17 -pthread -Wall -Wextra -ffp-contract=off -fstack-protector-strong $flags \
        -c "$source.cpp" -o "$tmp/${source##*/}.o"
done
# shellcheck disable=SC2086
"$cxx" -pthread $link "$tmp/preview.o" "$tmp/runtime.o" "$tmp/world.o" $libs -o "dist/editor/preview$ext"
# shellcheck disable=SC2086
"$cxx" -pthread $link "$tmp/mission_check.o" "$tmp/runtime.o" "$tmp/world.o" \
    "$tmp/events.o" "$tmp/routes.o" "$tmp/wac.o" "$tmp/landscape.o" $libs -o "dist/tools/mission_check$ext"
# shellcheck disable=SC2086
for tool in trace benchmark; do
    # shellcheck disable=SC2086
    "$cxx" -pthread $link "$tmp/$tool.o" "$tmp/scene.o" "$tmp/runtime.o" "$tmp/world.o" \
        "$tmp/events.o" "$tmp/routes.o" "$tmp/wac.o" "$tmp/landscape.o" $libs -o "dist/editor/$tool$ext"
done
