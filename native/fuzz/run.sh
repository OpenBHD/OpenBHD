#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
tmp=$(mktemp -d)
trap 'rm -rf -- "$tmp"' EXIT
"${CXX:-clang++}" -std=c++17 -O1 -g -fno-omit-frame-pointer \
    -fsanitize=fuzzer,address,undefined -fno-sanitize-recover=all \
    runtime.cpp fuzz/mission.cpp -o "$tmp/mission"
cd "$tmp"
mkdir corpus
printf 'map-seed' > corpus/start
./mission -seed=17 -runs=10000 -max_len=512 -timeout=5 -rss_limit_mb=1024 \
    -max_total_time=60 -print_final_stats=1 corpus
