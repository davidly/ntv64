"""Build PAL border and sprite multiplexing probes for SYS 49152."""
from pathlib import Path


def build(name, slot=0, right=0):
    page = 0xc3 if slot else 0xc1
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
        for offset in range(4):
            code.extend([0x9d, 0, high+offset])
    code.append(0xe8)
    branch(0xd0, clear)
    code.extend([0xa2, 79])
    copy = len(code)
    code.extend(bytes.fromhex(f'bd 00 {page:02x} 9d b8 05 ca'))  # row 11
    branch(0x10, copy)

    def store(address, value):
        code.extend([0xa9, value, 0x8d, address & 255, address >> 8])

    if slot:
        # A solid 24 x 21 sprite at $3000.
        code.extend(bytes.fromhex('a2 3f a9 ff 9d 00 30 ca 10 fa'))
        store(0x7f8+slot, 0xc0)

    # Wait for line 248. Move the bottom edge from 251 back to 247.
    frame = len(code)
    if slot:
        # Disable before Y wraps and set up the next frame.
        code.extend(bytes.fromhex('a9 ea cd 12 d0 d0 fb'))
        store(0xd015, 0)
        store(0xd010, right << slot)
        store(0xd000+slot*2, 94 if right else 4)
        store(0xd001+slot*2, 22)
        store(0xd027+slot, 2)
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
    if slot:
        store(0xd015, 1 << slot)
    edge = len(code)
    code.extend([0xea]*(14 if slot else 17))
    code.extend(bytes.fromhex('8c 16 d0 a9 08 8d 16 d0 ca f0'))
    code.append(13 if slot else 12)
    # Slots 4-7 consume five clocks on the next line. The extra clock
    # of padding and three fewer NOPs keep the next STY on clock 56.
    code.extend([0xbd, 0x50, page, 0x8d, 0x21, 0xd0])
    code.extend(bytes.fromhex('24 02 ea' if slot else '2c 02 00'))
    jump(edge)
    code.extend(bytes.fromhex('a9 06 8d 21 d0'))
    if slot:
        for y in (66, 110, 154, 198):
            code.extend([0xa9, y-10, 0xcd, 0x12, 0xd0, 0xd0, 0xfb])
            store(0xd001+slot*2, y)
            store(0xd027+slot, y//22)
            store(0xd010, 0)
            store(0xd000+slot*2, 90)
    jump(frame)
    code.extend(bytes((page-0xc0)*256-len(code)))
    for line in ['NTV64  /  PAL BORDER TEST', 'CYCLE 56   *   63 CLOCKS PER LINE']:
        code.extend(ord(c) & 63 for c in line.center(40))
    code.extend([6, 6, 14, 3, 13, 1, 7, 10, 2, 9, 0, 0, 6, 14, 3, 13, 1, 7, 10, 2])
    Path(__file__).with_name(name+'.prg').write_bytes(b'\x00\xc0' + code)


if __name__ == '__main__':
    build('borders')
    for slot in range(4, 8):
        for right in (0, 1):
            build(f'mux{slot}{right}', slot, right)
