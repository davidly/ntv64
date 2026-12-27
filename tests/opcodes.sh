#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
tmp=$(mktemp -d)
trap 'rm -f "$tmp/cpu"; rmdir "$tmp"' EXIT
"${CXX:-c++}" -std=c++17 -O3 -DTEST_6502 -I. tests/opcodes.cxx mos6502.cxx -o "$tmp/cpu"
python3 tests/opcodes.py "${1:-${TMPDIR:-/tmp}/ntv64-6502-2f6980a}" | "$tmp/cpu"
