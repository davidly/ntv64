#!/usr/bin/env bash
set -eu
cd "$(dirname "$0")/.."
tmp=$(mktemp -d)
trap 'rm -f "$tmp/monitor" "$tmp/sprites"; rmdir "$tmp"' EXIT
python3 build-roms.py
"${CXX:-c++}" -std=c++17 -I. tests/sprites.cxx -o "$tmp/sprites"
"$tmp/sprites"
"${CXX:-c++}" -std=c++17 -O3 -DNDEBUG -DMONITOR -DTEST_SHOOTER -I. $(pkg-config --cflags sdl2) \
    ntv64.cxx mos6502.cxx -o "$tmp/monitor" $(pkg-config --libs sdl2)
"$tmp/monitor" games/space-shooter.prg
"$tmp/monitor" games/space-shooter-15.prg
