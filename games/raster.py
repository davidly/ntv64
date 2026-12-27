"""Build a standalone PAL color-bar demo using only 6510 instructions."""
from math import sin, tau
from pathlib import Path

# $C000. Disable IRQs, sprites and the picture so the border color covers
# the whole display. Wait for raster bit 8 to rise and then fall.
code = bytearray.fromhex('78 a2 00 8e 15 d0 8e 11 d0 8e 20 d0 '
                         '2c 11 d0 10 fb 2c 11 d0 30 fb')


def delay(n):
    # LDY #n / DEY / BNE. Zero represents 256 iterations.
    code.extend([0xa0, n, 0x88, 0xd0, 0xfd])


delay(252)  # 1261 clocks, just over 20 scanlines
code.extend([0xa0, 0])
loop = len(code)
for page in range(0xc1, 0xc8):
    # LDA table,X / STA $D020. Page alignment makes every pair 8 clocks.
    code.extend([0xbd, 0, page, 0x8d, 0x20, 0xd0])
code.extend([0xe8, 0x88, 0xd0, (loop-len(code)-4) & 255])  # INX / DEY / BNE
# Seven pairs plus loop control = 63 clocks per line. The last branch
# saves one clock. Fill 56 more lines plus that clock before looping.
code.extend([0xa9, 0, 0x8d, 0x20, 0xd0, 0xe8])  # black margin, advance phase
delay(0)
delay(0)
delay(191)
code.extend([0x4c, loop, 0xc0])
assert 8 + 2*1281 + 956 + 3 == 56*63 + 1
assert len(code) < 256
code.extend(bytes(256-len(code)))

# Seven phase-shifted gradients scroll upward one row per video frame.
ramp = [0, 6, 14, 3, 13, 1, 7, 10, 8, 2, 9, 0, 0, 11, 4, 10,
        1, 15, 14, 6, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0]
for col in range(7):
    for row in range(256):
        offset = 11*sin(tau*col/7 + tau*row/128)
        code.append(ramp[int(row/2 + offset) % len(ramp)])
Path(__file__).with_suffix('.prg').write_bytes(b'\x00\xc0' + code)
