#!/usr/bin/env bash
# Download the unmodified GPLv3 game from its source repository.
set -eu
cd "$(dirname "$0")"
dest=queensfootsteps.d64
tmp=$(mktemp ./queen.XXXXXXXX)
trap 'rm -f "$tmp"' EXIT
curl -L --fail https://raw.githubusercontent.com/MGProduction/The-Queen-s-Footsteps/03bcd10baa787b6e46145829b5493ac0b7342638/bin/queensfootsteps.d64 -o "$tmp"
python3 - "$tmp" <<'PY'
import hashlib, sys
if hashlib.sha256(open(sys.argv[1], 'rb').read()).hexdigest() != 'e405cfa4e15586991d940554b63e3473ec517a4326eee812f9dd960fa70e4b7a':
    sys.exit("Unexpected disk image")
PY
if test -e "$dest"; then
    cmp "$dest" "$tmp"
else
    mv "$tmp" "$dest"
fi
