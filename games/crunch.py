"""Build a PAL sprite counter demo. SYS 49152, no assembler needed."""
from pathlib import Path

code = bytearray.fromhex('78 a2 00 8e 15 d0 8e 1a d0 8e 21 d0')


def branch(op, target):
    delta = target - len(code) - 2
    assert -128 <= delta < 128 and target//256 == (len(code)+2)//256
    code.extend([op, delta & 255])


def store(address, value):
    code.extend([0xa9, value, 0x8d, address & 255, address >> 8])


def delay(count):
    code.extend([0xa0, count % 256, 0x88, 0xd0, 0xfd])


# Copy the screen, color RAM and shared 64-byte shape into VIC bank 0.
copy = len(code)
for high in range(4):
    code.extend([0xbd, 0, 0xc2+high, 0x9d, 0, 4+high,
                 0xbd, 0, 0xc6+high, 0x9d, 0, 0xd8+high])
code.extend(bytes.fromhex('bd 00 ca 9d 00 30 e8'))
branch(0xd0, copy)
store(0xd020, 6)
for i, x in enumerate([56, 160, 264]):
    store(0xd000+2*i, x & 255)
    store(0xd001+2*i, 111)
    store(0xd027+i, [3, 13, 7][i])
store(0xd010, 4)
store(0xd01d, 7)
store(0xd015, 7)
code.extend([0x4c, 0, 0xc1])
assert len(code) <= 256
code.extend(bytes(256-len(code)))

# Wait for the high raster bit. Two reads 62 clocks apart agree only at
# the start of a PAL line. A retry takes 71 clocks, coprime to 63.
code.extend(bytes.fromhex('2c 11 d0 10 fb'))
store(0xd017, 6)
align = len(code)
code.extend(bytes.fromhex('ea ad 12 d0'))
code.extend([0xea]*29)
code.extend(bytes.fromhex('cd 12 d0'))
branch(0xd0, align)
for read, exit_op in [('2c 11 d0', 0x10), ('cd 12 d0', 0xf0)]:
    if exit_op == 0xf0:
        code.extend([0xa9, 50])
    wait = len(code)
    code.extend(bytes.fromhex(read))
    code.extend([exit_op, 30])
    code.extend([0xea]*27)
    code.extend([0x4c, wait & 255, 0xc1])

# Line 50 offset 18 to line 112 cycle 15. Eight bad lines and three
# consecutive sprite DMA slots steal clocks from this read-only delay.
assert 62*63+15-18 - 8*43-9 == 2*1281+976+6+6
delay(256)
delay(256)
delay(195)
code.extend(bytes.fromhex('ea ea ea'))
store(0xd017, 2)
code.extend([0x4c, 0, 0xc1])
assert len(code) <= 512
code.extend(bytes(512-len(code)))

screen = bytearray([32]*1024)
colors = bytearray([1]*1024)


def label(row, center, text, color):
    start = row*40+center-len(text)//2
    for i, c in enumerate(text):
        screen[start+i] = ord(c) & 63
        colors[start+i] = color


label(2, 20, 'VIC-II   /   SPRITE CRUNCH', 1)
label(4, 20, 'PAL     $D017     CYCLE 15', 12)
for i, (title, rows, color) in enumerate(zip(
        ['NORMAL', 'EXPANDED', 'CRUNCHED'], [21, 42, 43], [3, 13, 7])):
    label(15, 7+13*i, title, color)
    label(17, 7+13*i, f'{rows} ROWS', 15)
label(21, 20, 'ONE SHAPE   /   THREE COUNTERS', 14)
screen[1016:1019] = bytes([0xc0]*3)
code.extend(screen+colors)

# A little saucer with a dome, portholes, landing legs and exhaust.
shape = [0x001800,0x003c00,0x007e00,0x00ff00,0x01c380,0x0381c0,0x0781e0,
         0x0ffff0,0x3ffffc,0x7ffffe,0xe66667,0xffffff,0x7ffffe,0x1ffff8,
         0x0700e0,0x061860,0x0c3c30,0x1e1838,0x003c00,0x001800,0x001800]
for row in shape:
    code.extend(row.to_bytes(3, 'big'))
code.append(0)
Path(__file__).with_suffix('.prg').write_bytes(b'\x00\xc0'+code)
