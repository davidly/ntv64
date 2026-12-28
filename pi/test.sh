#!/usr/bin/env bash
set -eu
cd "$(dirname "$0")/.."
tmp=$(mktemp -d)
trap 'rm -f "$tmp/test" "$tmp/mock"; rmdir "$tmp"' EXIT
"${CXX:-c++}" -std=c++17 -O2 -DNTV64_PI pi/test.cxx -o "$tmp/test"
"$tmp/test"
"${CXX:-c++}" -std=c++17 -O2 pi/mock.cxx -Wl,--wrap=open,--wrap=ioctl -o "$tmp/mock"
"$tmp/mock"
