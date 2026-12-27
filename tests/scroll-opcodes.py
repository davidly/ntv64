"""Build a test variant of Jared Evans' MIT shooter (games/Scroll-LICENSE.txt)."""
from pathlib import Path
import sys

prg = bytearray(Path('games/scroll.prg').read_bytes())
offset = 2 + 0x0fbc - int.from_bytes(prg[:2], 'little')
# ss_inner: LDA sortJ / BEQ ss_place / TAX / DEX
# LAX loads both registers, then AXS #1 sets X to (A & X) - 1.
# The following CMP replaces carry before the next conditional branch.
if prg[offset:offset+7] != bytes.fromhex('ad 48 36 f0 1f aa ca'):
    raise SystemExit('Unexpected sprite sort routine')
prg[offset:offset+7] = bytes.fromhex('af 48 36 f0 1f cb 01')
Path(sys.argv[1]).write_bytes(prg)
