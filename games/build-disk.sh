#!/usr/bin/env bash
# Build a fresh image with cc1541. Keep the local PRGs unchanged.
set -eu
cd "$(dirname "$0")"
tmp=$(mktemp -d)
trap 'rm -f "$tmp/games.d64"; rmdir "$tmp"' EXIT
cc1541 -n 'ntv64 games' -i '64 2a' \
    -f scroll -w scroll.prg -f snake -w snake64.prg -f 2048 -w t2048.prg \
    -f shooter -w space-shooter.prg -f shooter15 -w space-shooter-15.prg \
    -f rocket -w rocketlnd.prg -f bitmap -w bitmap.prg "$tmp/games.d64"
mv "$tmp/games.d64" games.d64
