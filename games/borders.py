"""Standalone 6510 demonstration of PAL VIC-II border comparisons."""
from pathlib import Path

# SYS 49152. Clear text and color RAM and print two lines of screen codes.
code = bytearray.fromhex('78 a2 00 8e 15 d0 8e 20 d0 8e ff 3f 8e 1a d0')


def branch(op, target):
    distance = target - len(code) - 2
    assert -128 <= distance < 128
    code.extend([op, distance & 255])


def jump(target):
    code.extend([0x4c, target & 255, 0xc0 + target//256])


clear = len(code)
for value, high in [(32, 4), (1, 0xd8)]:
    code.extend([0xa9, value])
    for page in range(4):
        code.extend([0x9d, 0, high+page])
code.append(0xe8)
branch(0xd0, clear)
code.extend([0xa2, 79])
copy = len(code)
code.extend(bytes.fromhex('bd 00 c1 9d b8 05 ca'))  # row 11
branch(0x10, copy)

# Wait for line 248. Move the bottom edge from 251 back to 247.
frame = len(code)
code.extend(bytes.fromhex('a9 f8 cd 12 d0 d0 fb a9 13 8d 11 d0'))
code.extend(bytes.fromhex('2c 11 d0 10 fb a9 1b 8d 11 d0'))  # restore after 255
code.extend(bytes.fromhex('a2 14 a0 00'))  # X = 20 open lines, Y = 0

# Two reads of $D012, 62 clocks apart, agree only at the start of
# a line. The 71-clock retry loop visits all 63 possible phases.
align = len(code)
code.extend(bytes.fromhex('ea ad 12 d0'))
code.extend([0xea]*29)
code.extend(bytes.fromhex('cd 12 d0'))
branch(0xd0, align)

# Keep the phase while waiting for the ninth raster bit to clear and
# then for line 22. A taken exit branch adds one clock.
for read, exit_op in [('2c 11 d0', 0x10), ('cd 12 d0', 0xf0)]:
    if exit_op == 0xf0:
        code.extend([0xa9, 22])
    wait = len(code)
    code.extend(bytes.fromhex(read))
    code.extend([exit_op, 30])
    code.extend([0xea]*27)
    jump(wait)

# At offset 18, burn 34 clocks then STY $D016 in cycle 56. Restore
# 40 columns on cycle 62. There is no right edge until the next line.
edge = len(code)
code.extend([0xea]*17)
code.extend(bytes.fromhex('8c 16 d0 a9 08 8d 16 d0 ca f0 0c'))
# The following line begins with an open left border. Change color
# before the first visible dot and return to offset 18.
code.extend(bytes.fromhex('bd 50 c1 8d 21 d0 2c 02 00 4c'))
code.extend([edge & 255, 0xc0 + edge//256])
code.extend(bytes.fromhex('a9 06 8d 21 d0'))
jump(frame)
assert len(code) <= 256
code.extend(bytes(256-len(code)))
for line in ['NTV64  /  PAL BORDER TEST', 'CYCLE 56   *   63 CLOCKS PER LINE']:
    code.extend(ord(c) & 63 for c in line.center(40))
code.extend([6, 6, 14, 3, 13, 1, 7, 10, 2, 9, 0, 0, 6, 14, 3, 13, 1, 7, 10, 2])
Path(__file__).with_suffix('.prg').write_bytes(b'\x00\xc0' + code)
