#!/usr/bin/env bash
set -eu
cd "$(dirname "$0")"
src=$PWD
tmp=$(mktemp -d)
trap 'rm -f "$tmp"/{sunset,terrain,colors}.bin; rmdir "$tmp"' EXIT
cd "$tmp"
python3 "$src/art.py"
acme -I "$src/.." -f cbm -o "$src/../bitmap.prg" "$src/intro.asm"
