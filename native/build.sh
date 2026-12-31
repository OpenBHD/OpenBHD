#!/bin/sh
set -eu
cd "$(dirname "$0")"
if [ "${MSYSTEM:-}" = UCRT64 ]; then
    export MINGW_CXX="${MINGW_CXX:-g++}"
    export MINGW_WINDRES="${MINGW_WINDRES:-windres}"
    export PYTHON="${PYTHON:-python}"
fi
case ${BHD_BUILD:-release} in
    release) set_flags='-O3 -DNDEBUG -flto=2 -ffunction-sections -fdata-sections -Wl,--gc-sections -s' ;;
    debug)   set_flags='-Og -g -fno-omit-frame-pointer' ;;
    *) echo 'BHD_BUILD must be release or debug' >&2; exit 2 ;;
esac
out=${1:-../dist/native}
mkdir -p "$out"
set --
case ${BHD_VULKAN:-0} in
    0) ;;
    1)
        renderer=${OPENBHD_RENDERER:-../../OpenBHD-Renderer}
        sdk=${SDL3_MINGW:?Set SDL3_MINGW to the SDL x86_64-w64-mingw32 directory}
        if [ ! -f "$sdk/bin/SDL3.dll" ] || [ ! -f "$sdk/../LICENSE.txt" ]; then
            echo "Expected the SDL3 MinGW SDK from native/fetch_sdl_mingw.sh" >&2
            exit 2
        fi
        sh "$renderer/tools/native_shaders.sh" "$out"
        set -- -DBHD_VULKAN -DSDL_MAIN_HANDLED -I"$sdk/include" -I"$out" -I"$renderer/src/native" \
            "$renderer/src/native/presenter.cpp" "$renderer/src/native/geometry.cpp" "$sdk/lib/libSDL3.dll.a"
        ;;
    *) echo 'BHD_VULKAN must be 0 or 1' >&2; exit 2 ;;
esac
report_flags=
report_libs=-lwinhttp
if [ "${OPENBHD_REPORTS:-1}" = 0 ]; then
    report_flags=-DOPENBHD_NO_REPORTS
    report_libs=
fi
sh build_finish.sh "$out"
# Split only the fixed, space-separated options above.
# shellcheck disable=SC2086
"${MINGW_CXX:-x86_64-w64-mingw32-g++}" -std=c++17 -pthread -Wall -Wextra -static $set_flags \
    -ffp-contract=off -fstack-protector-strong -Wl,--dynamicbase,--high-entropy-va,--nxcompat \
    -municode -mwindows $report_flags @client.rsp "$out/weapon_finish.o" "$@" -lws2_32 -lwinmm -lgdi32 -lcomdlg32 -lshell32 -lole32 -luuid $report_libs -o "$out/BHD64.exe"

if [ "${BHD_VULKAN:-0}" = 1 ]; then
    cp "$sdk/bin/SDL3.dll" "$out/"
    cp "$sdk/../LICENSE.txt" "$out/SDL3-LICENSE.txt"
fi
cp Enhanced.cmd enhanced.sh "$out/"
