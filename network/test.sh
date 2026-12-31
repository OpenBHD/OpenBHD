#!/bin/sh
set -eu
cd "$(dirname "$0")"
out=$(mktemp -d "${TMPDIR:-/tmp}/bhd-discovery.XXXXXXXX")
trap 'rm -f "$out/bhd-lan" "$out/tests"; rmdir "$out"' EXIT
build() {
    "${CXX:-g++}" -std=c++17 -O1 -Wall -Wextra -Werror -fsanitize=address,undefined \
        -fno-sanitize-recover=all "$@"
}
build tests.cpp -o "$out/tests"
build discovery.cpp main.cpp -o "$out/bhd-lan"
"$out/tests"
python3 -B fixtures.py "$out/bhd-lan"
