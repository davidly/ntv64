#!/usr/bin/env bash
set -eu
cd "$(dirname "$0")/.."
bash monitor/m.sh
"${CXX:-c++}" -std=c++17 -O3 -DNDEBUG -I. $(pkg-config --cflags sdl2) \
    launcher/launcher.cxx -o launcher/launcher $(pkg-config --libs sdl2)
