#!/usr/bin/env bash
set -eu
cd "$(dirname "$0")/.."
tmp=$(mktemp -d)
trap 'rm -f "$tmp/monitor"; rmdir "$tmp"' EXIT
python3 build-roms.py
"${CXX:-c++}" -std=c++17 -O3 -DNDEBUG -DMONITOR -DTEST_KEYBOARD -I. $(pkg-config --cflags sdl2) \
    ntv64.cxx mos6502.cxx -o "$tmp/monitor" $(pkg-config --libs sdl2)
SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy "$tmp/monitor"
