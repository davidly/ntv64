#!/usr/bin/env bash
set -eu
cd "$(dirname "$0")/.."
cxx=${CXX:-c++}
"$cxx" -std=c++17 -O2 pi/diagnostic.cxx -o pi/diagnostic
if [[ ${1:-} == --diagnostic ]]; then exit 0; fi
python3 build-roms.py
pkg-config --exists --print-errors sdl2
"$cxx" -std=c++17 -O3 -DNDEBUG -DNTV64_PI -DMONITOR -I. $(pkg-config --cflags sdl2) \
    ntv64.cxx mos6502.cxx -o pi/monitor $(pkg-config --libs sdl2)
"$cxx" -std=c++17 -O3 -DNDEBUG -DNTV64_PI -I. $(pkg-config --cflags sdl2) \
    launcher/launcher.cxx -o pi/launcher $(pkg-config --libs sdl2)
