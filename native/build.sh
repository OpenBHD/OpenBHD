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
sh build_finish.sh "$out"
# Split only the fixed, space-separated options above.
# shellcheck disable=SC2086
"${MINGW_CXX:-x86_64-w64-mingw32-g++}" -std=c++17 -pthread -Wall -Wextra -static $set_flags \
    -ffp-contract=off -fstack-protector-strong -Wl,--dynamicbase,--high-entropy-va,--nxcompat \
    -municode -mwindows @client.rsp "$out/weapon_finish.o" -lws2_32 -lwinmm -lgdi32 -lcomdlg32 -o "$out/BHD64.exe"

cp Enhanced.cmd enhanced.sh "$out/"
