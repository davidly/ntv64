#!/usr/bin/env bash
set -eu
cd "$(dirname "$0")/.."
tmp=$(mktemp -d)
trap 'rm -f "$tmp/timers"; rmdir "$tmp"' EXIT
"${CXX:-c++}" -std=c++17 -I. tests/timers.cxx -o "$tmp/timers"
"$tmp/timers"
python3 tests/timers.py
