#!/usr/bin/env bash
set -eu
cd "$(dirname "$0")/.."
test -f games/queensfootsteps.d64 || ./games/get-queen.sh
tmp=$(mktemp -d)
trap 'rm -f "$tmp/monitor" "$tmp/queen.d64" "$tmp/queen.saves.d64"; rmdir "$tmp"' EXIT
python3 build-roms.py
"${CXX:-c++}" -std=c++17 -O3 -DNDEBUG -DMONITOR -DTEST_QUEEN -I. $(pkg-config --cflags sdl2) \
    ntv64.cxx mos6502.cxx -o "$tmp/monitor" $(pkg-config --libs sdl2)
cp games/queensfootsteps.d64 "$tmp/queen.d64"
"$tmp/monitor" "$tmp/queen.d64" '*'
test -s "$tmp/queen.saves.d64"
NTV64_TEST_RESTORE=1 "$tmp/monitor" "$tmp/queen.d64" '*'
cmp "$tmp/queen.d64" games/queensfootsteps.d64
