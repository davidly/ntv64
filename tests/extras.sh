#!/usr/bin/env bash
set -eu
cd "$(dirname "$0")/.."
python3 build-roms.py
python3 games/get-extras.py
tmp=$(mktemp -d)
trap 'rm -f "$tmp/extras" "$tmp/"*.d64; rmdir "$tmp"' EXIT
"${CXX:-c++}" -std=c++17 -O3 -DMONITOR -I. $(pkg-config --cflags sdl2) \
    tests/extras.cxx mos6502.cxx -o "$tmp/extras" $(pkg-config --libs sdl2)
unset NTV64_1541 NTV64_TEST_RESTORE
export NTV64_MUTE=1
for game in mm pong wolf rays-pills hangman-xl-packed defuse64 \
            ghosthour dreadcastle-1.2 cryptmorrow-1.0.1 parking laserinvaders hammurabi \
            TinyBubbles hearts c64maze c64circuits tenlander balloonflight ronino \
            panik_boom snek64 crowboy nature rex; do
    "$tmp/extras" "$game"
done

# Use disposable disks so save tests cannot touch a player's sidecar.
for game in blackjack briscola unigames motron gladsheim raid; do
    cp "games/extras/$game.d64" "$tmp/"
    "$tmp/extras" "$game" "$tmp"
    cmp "games/extras/$game.d64" "$tmp/$game.d64"
done

for game in cubism-logo cubism-sine caruso-sine caruso-many caruso-split ballnchain beltrunner corescape goftancient metalmayhem minotrace overload plekthora portalbuster shalldom; do
    if test -f "games/extras/$game.prg"; then "$tmp/extras" "$game"; fi
done

for game in bcjoywadx lightcycle kosmodrom bricks konia pogobot1.2 sfirehawk64; do
    if test -f "games/extras/$game.prg"; then
        "$tmp/extras" "$game"
        echo "$game passed"
    fi
done

export NTV64_1541=1
"$tmp/extras" raid "$tmp"
cmp games/extras/raid.d64 "$tmp/raid.d64"
if test -f games/extras/mineshaftgap.d64; then
    cp games/extras/mineshaftgap.d64 "$tmp/"
    "$tmp/extras" mineshaftgap "$tmp"
    NTV64_TEST_RESTORE=1 "$tmp/extras" mineshaftgap "$tmp"
    cmp games/extras/mineshaftgap.d64 "$tmp/mineshaftgap.d64"
fi

for game in termwalker soilediron brokenaltars comchinko roguebot trenchangle; do
    if test -f "games/extras/$game.d64"; then
        cp "games/extras/$game.d64" "$tmp/"
        "$tmp/extras" "$game" "$tmp"
        cmp "games/extras/$game.d64" "$tmp/$game.d64"
        echo "$game passed"
    fi
done

for game in stercore_xd death_weapon dead_test; do
    if test -f "games/extras/$game.crt"; then "$tmp/extras" "$game"; fi
done
