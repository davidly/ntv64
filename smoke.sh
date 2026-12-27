#!/usr/bin/env bash
set -eu
cd "$(dirname "$0")"
python3 tests/smoke.py

tmp=$(mktemp -d)
trap 'rm -f "$tmp/cycles"; rmdir "$tmp"' EXIT
"${CXX:-c++}" -std=c++17 -O2 -DTEST_6502 -I. tests/cycles.cxx mos6502.cxx -o "$tmp/cycles"
"$tmp/cycles"
