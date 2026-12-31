#!/bin/sh
set -eu
cd "$(dirname "$0")"
out=${1:-../dist}
case ${BHD_BUILD:-release} in
    release|debug) ;;
    *) echo 'BHD_BUILD must be release or debug' >&2; exit 2 ;;
esac
mkdir -p "$out"
build() {
    compiler=$1
    target=$2
    shift 2
    case "$target" in
        *.exe) set -- -Wl,--dynamicbase,--high-entropy-va,--nxcompat "$@" ;;
        bhd-lan)
            if [ "$(uname -s)" = Linux ]; then
                set -- -fPIE -pie -Wl,-z,relro,-z,now,-z,noexecstack -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=2 "$@"
            fi ;;
    esac
    if [ "${BHD_BUILD:-release}" = debug ]; then
        set -- -Og -g -fno-omit-frame-pointer "$@"
    else
        set -- -O2 -DNDEBUG -s "$@"
    fi
    "$compiler" -std=c++17 -Wall -Wextra -Werror -fstack-protector-strong \
        discovery.cpp main.cpp -o "$out/$target" "$@"
}
case "$(uname -s)" in
    MINGW*|MSYS*|UCRT*) build "${CXX:-g++}" bhd-lan.exe -static -lws2_32 ;;
    *)
        build "${CXX:-g++}" bhd-lan
        if command -v "${MINGW_CXX:-x86_64-w64-mingw32-g++}" >/dev/null; then
            build "${MINGW_CXX:-x86_64-w64-mingw32-g++}" bhd-lan.exe -static -lws2_32
        fi
        ;;
esac
