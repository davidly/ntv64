"""Build a standalone PAL C64 light pen probe at $C000."""
from pathlib import Path

code = bytearray()
screen = bytearray(b' ' * 1024)


def emit(data):
    code.extend(bytes.fromhex(data))


def addr(op, address):
    code.extend([op, address & 255, address >> 8])


def store(address, value):
    code.extend([0xa9, value])
    addr(0x8d, address)


def label(row, text):
    start = row * 40 + 4
    screen[start:start+len(text)] = bytes(ord(c) & 63 for c in text)


def sample(row):
    for i, reg in enumerate([0xd013, 0xd014, 0xd019]):
        dest = 0x400 + 40*row + 20 + 4*i
        addr(0xad, reg)
        if i == 2:
            emit('29 08')
        emit('48 4a 4a 4a 4a aa bd 00 c3')
        addr(0x8d, dest)
        emit('68 29 0f aa bd 00 c3')
        addr(0x8d, dest+1)
    if row != 11:  # leave live IRQ evidence visible for photographs
        store(0xd019, 8)


label(2, 'PAL VIC-II    /    LIGHT PEN')
label(5, '                X   Y   IRQ')
label(7, 'PB4 EDGE')
label(9, 'HELD LOW')
label(11, 'LIVE')
label(15, 'AIM THE PEN OR CLICK THE SCREEN')
label(17, 'VALUES IN HEX    IRQ BIT 3')
label(21, 'RESET TO EXIT')
emit('78 a2 00')  # SEI, LDX #0
loop = len(code)
for page in range(4):
    addr(0xbd, 0xc400+256*page)
    addr(0x9d, 0x400+256*page)
    emit('a9 01')
    addr(0x9d, 0xd800+256*page)
code.extend([0xe8, 0xd0, (loop-len(code)-3) & 255])
store(0xd020, 6)
store(0xd021, 0)
store(0xd01a, 0)
store(0xdc02, 0)
store(0xdc03, 0)
store(0xdc01, 0)
# Two raster reads 62 clocks apart agree only on cycles 1 and 63.
# Retry after 71 clocks, coprime with the 63 clocks on a PAL line.
emit('2c 11 d0 10 fb')
align = len(code)
emit('ea ad 12 d0')
code.extend([0xea]*29)
emit('cd 12 d0')
code.extend([0xd0,(align-len(code)-2)&255])
# Keep that phase until line 40 by taking exactly 63 cycles per retry.
for read, exit_op in [('2c 11 d0',0x10), ('cd 12 d0',0xf0)]:
    if exit_op == 0xf0:
        emit('a9 28')
    wait = len(code)
    emit(read)
    code.extend([exit_op,30])
    code.extend([0xea]*27)
    addr(0x4c,0xc000+wait)
    assert len(code) < 256
store(0xd019, 8)
store(0xdc03, 16)  # enable the low output
emit('ea ea')
sample(7)
emit('2c 11 d0 10 fb 2c 11 d0 30 fb ea ea')
sample(9)
store(0xdc03, 0)
live = len(code)
emit('2c 11 d0 10 fb 2c 11 d0 30 fb')
sample(11)
addr(0x4c, 0xc000+live)
assert len(code) <= 0x300
code = code.ljust(0x300, b'\x00') + bytes(range(48, 58)) + bytes(range(1, 7))
Path(__file__).with_suffix('.prg').write_bytes(b'\x00\xc0'+code.ljust(0x400, b'\x00')+screen)
