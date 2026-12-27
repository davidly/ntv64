#!/usr/bin/env bash
set -eu
cd "$(dirname "$0")/.."
tmp=$(mktemp -d)
trap 'rm -f "$tmp/monitor" "$tmp/sprites" "$tmp/sort.prg"; rmdir "$tmp"' EXIT
python3 build-roms.py
"${CXX:-c++}" -std=c++17 -I. tests/sprites.cxx -o "$tmp/sprites"
"$tmp/sprites"
"${CXX:-c++}" -std=c++17 -O3 -DNDEBUG -DMONITOR -DTEST_SCROLL -I. $(pkg-config --cflags sdl2) \
    ntv64.cxx mos6502.cxx -o "$tmp/monitor" $(pkg-config --libs sdl2)
"$tmp/monitor" games/scroll.prg
NTV64_TEST_MATRIX=1 "$tmp/monitor" games/scroll.prg
python3 tests/scroll-opcodes.py "$tmp/sort.prg"
NTV64_TEST_SORT=1 "$tmp/monitor" "$tmp/sort.prg"
