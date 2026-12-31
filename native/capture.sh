#!/bin/sh
set -eu
if [ "$#" -lt 3 ]; then
    echo "Usage: sh native/capture.sh GAME OUT [--classic|--ultrawide|--4k] [--enhanced] [--look YAW_DELTA PITCH] [--opening|--sky|--lean|--stances|--watch|--sequence|--trace|--water|--detail] CODE..." >&2
    exit 2
fi
game=$(realpath "$1")
mkdir -p "$2"
out=$(realpath "$2")
shift 2
cd "$(dirname "$0")"
mkdir -p ../dist/native
case " $* " in
    *" --enhanced "*)
        (cd ../dist/native && python3 -B ../../weapons/finishes.py)
        export BHD_FINISH_ATLAS="$PWD/../dist/native/finishes.bin"
        ;;
esac
"${CXX:-g++}" -std=c++17 -pthread -O2 -Wall -Wextra capture.cpp runtime.cpp events.cpp wac.cpp \
    routes.cpp scene.cpp landscape.cpp world.cpp -o ../dist/native/capture
../dist/native/capture "$game" "$out" "$@"
