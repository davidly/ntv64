"""Build a PAL extended-color text and invalid-mode probe at $C000."""
from pathlib import Path

code = bytearray.fromhex('78 a2 00 8e 15 d0 8e 1a d0 8e 20 d0')


def store(address, value):
    code.extend([0xa9, value, 0x8d, address & 255, address >> 8])


# Default bank, uppercase character ROM, white ink on four backgrounds.
store(0xd018, 0x14)
for i, color in enumerate((6, 2, 5, 4)):
    store(0xd021+i, color)
store(0xd011, 0x5b)
store(0xd016, 8)
loop = len(code)
for page in range(4):
    code.extend([0xbd, 0, 0xc1+page, 0x9d, 0, 4+page])
code.extend([0xa9, 1])
for page in range(4):
    code.extend([0x9d, 0, 0xd8+page])
code.extend([0xe8, 0xd0, (loop-len(code)-3) & 255])

# Switch one register per line, away from bad lines. The three illegal
# combinations should produce an uninterrupted black stripe.
frame = len(code)
code.extend(bytes.fromhex('2c 11 d0 10 fb 2c 11 d0 30 fb'))
for line, reg, value in [(102,0x16,24), (118,0x11,0x7b),
                         (134,0x16,8), (150,0x11,0x5b)]:
    code.extend([0xa9,value,0xa2,line,0xec,0x12,0xd0,0xd0,0xfb,0x8d,reg,0xd0])
code.extend([0x4c, frame, 0xc0])
assert len(code) <= 256
code.extend(bytes(256-len(code)))

screen = bytearray()
for y in range(25):
    for x in range(40):
        group = x//10
        label = {1:' VIC-II   ', 3:'  ECM     ', 5:'  ABCD    ',
                 14:'  ABCD    ', 16:'  0123    ', 23:'  $D02'+str(group+1)+'   '}.get(y)
        glyph = label[x%10] if label else ' '
        if 18 <= y <= 21:
            glyph = ' .+*'[min(x%10,9-x%10,y-18,21-y)+1]
        screen.append((group<<6) | (ord(glyph)&63))
Path(__file__).with_suffix('.prg').write_bytes(b'\x00\xc0'+code+screen+bytes(24))
