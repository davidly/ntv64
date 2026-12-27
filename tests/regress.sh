#!/usr/bin/env bash
# Run from any directory. An optional cache path enables the CPU vectors.
set -euo pipefail
cd "$(dirname "$0")/.."
export SDL_AUDIODRIVER=dummy SDL_VIDEODRIVER=dummy
unset NTV64_MUTE
./m.sh
./monitor/m.sh
./smoke.sh
./monitor/monitor --smoke
./tests/raster.sh
./tests/timers.sh
python3 tests/banking.py
python3 tests/drive.py
./tests/keyboard.sh
tmp=$(mktemp -d)
trap 'rm -f "$tmp/sid"; rmdir "$tmp"' EXIT
"${CXX:-c++}" -std=c++17 -O2 tests/sid.cxx -o "$tmp/sid"
"$tmp/sid"
python3 test-sound.py
# Opt into third-party game downloads. A source checkout supports all core tests.
if [[ ${NTV64_GAMES:-0} == 1 ]]; then
    for file in games.d64 bitmap.prg scroll.prg space-shooter.prg space-shooter-15.prg rocketlnd.prg snake64.prg t2048.prg; do
        [[ -f games/$file ]] || { echo "Missing games/$file (see README.md)" >&2; exit 1; }
    done
    for test in extras disk bitmap scroll shooter rocket snake t2048 queen; do
        echo "Running $test"
        "./tests/$test.sh"
    done
fi
if (( $# )); then ./tests/opcodes.sh "$1"; fi
echo "Regression suite passed"
