#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
"${CXX:-g++}" -std=c++17 -O2 -Wall -Wextra -Werror -I. tools/client_sandbox_test.cpp -o "$out/test"
(cd "$out" && ./test)
