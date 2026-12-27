#!/usr/bin/env bash
set -eu
cd "$(dirname "$0")/.."
python3 build-roms.py
pkg-config --print-errors --exists sdl2
"${CXX:-c++}" -std=c++17 -O3 -DNDEBUG -DMONITOR -I. $(pkg-config --cflags sdl2) \
    ntv64.cxx mos6502.cxx -o monitor/monitor $(pkg-config --libs sdl2)
