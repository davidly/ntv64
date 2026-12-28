#!/usr/bin/env bash
set -eu
cd "$(dirname "$0")/.."
tmp=$(mktemp -d)
trap 'rm -f "$tmp/raster" "$tmp/cartridge"; rmdir "$tmp"' EXIT
python3 build-roms.py
for demo in lightpen raster borders crunch ecm dma; do python3 "games/$demo.py"; done
"${CXX:-c++}" -std=c++17 -O2 -I. $(pkg-config --cflags sdl2) tests/raster.cxx mos6502.cxx -o "$tmp/raster" $(pkg-config --libs sdl2)
"$tmp/raster"
"${CXX:-c++}" -std=c++17 -O2 -I. $(pkg-config --cflags sdl2) tests/cartridge.cxx mos6502.cxx -o "$tmp/cartridge" $(pkg-config --libs sdl2)
"$tmp/cartridge"
