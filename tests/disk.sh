#!/usr/bin/env bash
set -eu
cd "$(dirname "$0")/.."
tmp=$(mktemp -d)
trap 'rm -f "$tmp/write.d64" "$tmp/write.saves.d64" "$tmp/monitor" "$tmp/disk"; rmdir "$tmp"' EXIT
python3 build-roms.py
python3 tests/disk.py
"${CXX:-c++}" -std=c++17 -I. tests/disk.cxx -o "$tmp/disk"
"$tmp/disk" "$tmp"
"${CXX:-c++}" -std=c++17 -O3 -DNDEBUG -DMONITOR -DTEST_SCROLL -DTEST_DISK -I. $(pkg-config --cflags sdl2) \
    ntv64.cxx mos6502.cxx -o "$tmp/monitor" $(pkg-config --libs sdl2)
"$tmp/monitor" games/games.d64
