"""Run a real SYS program through the PRG loader and the 6510 core."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
basic, chars, kernal = [next((root / 'roms').glob(name+'-*.bin')).read_bytes()
                        for name in ('basic', 'chargen', 'kernal')]
image = bytearray(65536)
image[0x801:0x80d] = bytes.fromhex('0b 08 0a 00 9e 32 30 36 34 00 00 00')
code = bytearray([0x78])  # SEI
checks = []


def store(address, value):
    code.extend([0xa9, value, 0x8d, address & 255, address >> 8])


def expect(value, description):
    checks.append(description)
    # CMP immediate / BEQ skip / LDA check number / STA $c000
    code.extend([0xc9, value, 0xf0, 5, 0xa9, len(checks), 0x8d, 0, 0xc0])


def read(address, value, description):
    code.extend([0xad, address & 255, address >> 8])
    expect(value, description)


store(0xc000, 0)
# Changing the output latch while pins are inputs must leave their
# previously driven values intact until they are outputs again.
for driven, pins in ((0, 0x17), (0x55, 0x57), (0xaa, 0x9f), (255, 0xdf)):
    store(0, 255)
    store(1, driven)
    store(0, 0)
    store(1, driven ^ 255)
    read(1, pins, 'retained processor port inputs')
    store(0, 255)
    read(1, driven ^ 255, 'processor port output latch')
store(0, 0x2f)
store(1, 0x37)
# CIA2 PA6/7 read the IEC bus, not the previous output latch.
store(0xdd02, 0x3f)
for latch, expected in [(7, 0xc7), (0x17, 0x97), (0x27, 0x67), (0x37, 0x37)]:
    store(0xdd00, latch)
    read(0xdd00, expected, f'IEC loopback {latch}')
store(0xdd02, 0)
read(0xdd00, 255, 'CIA2 inputs released')
store(0xdd00, 7)
store(0xdd02, 0x3f)
# Empty IO1/IO2 must not echo expansion-register writes. GEOS probes
# for an REU here before starting its RAM transfer routines.
# Select the zero-filled second VIC bank for predictable floating reads.
store(0xdd00, 6)
for address in (0xde00, 0xdeff, 0xdf00, 0xdf02, 0xdfff):
    store(1, 0x30)
    store(address, 0x56)
    store(1, 0x35)
    store(address, 0x12)
    read(address, 0, f'empty expansion port {address:04x}')
    store(1, 0x33)
    read(address, chars[address & 4095], 'character ROM at expansion address')
    store(1, 0x30)
    read(address, 0x56, 'expansion write preserved underlying RAM')
store(1, 0x37)
store(0xdd00, 7)
store(0xa000, 0x51)
store(0xe000, 0x52)
store(0xd020, 5)
store(1, 0x33)
store(0xd020, 0x53)  # writes beneath character ROM
for pins in range(8):
    store(1, 0x30 | pins)
    read(0xa000, basic[0] if pins & 3 == 3 else 0x51, f'BASIC map {pins}')
    read(0xe000, kernal[0] if pins & 2 else 0x52, f'KERNAL map {pins}')
    expected = [0x53, chars[32], chars[32], chars[32], 0x53, 0xf5, 0xf5, 0xf5]
    read(0xd020, expected[pins], f'I/O map {pins}')

store(1, 0x30)
store(0, 0x28)
read(0xa000, basic[0], 'input pins pulled high')
code.extend([0xa5, 1, 0x29, 7])
expect(7, 'port readback')
store(0, 0x2f)
read(0xa000, 0x51, 'output latch retained')
code.extend([0xee, 0, 0xa0, 0x0e, 0x20, 0xd0])  # INC, ASL
read(0xa000, 0x52, 'increment hidden RAM')
read(0xd020, 0xa6, 'shift hidden RAM')
store(0xba, 8)
for i, address in enumerate((0xa100, 0xd100, 0xe5cd, 0xffd5, 0x9fff)):
    image[address:address+3] = bytes([0xa9, 90+i, 0x60])
    if address == 0x9fff:
        store(0xa000, 90+i)  # restore immediate overwritten by the write tests
    code.extend([0x20, address & 255, address >> 8])
    expect(90+i, f'execute at ${address:04x}')
image[0xfffe:] = bytes.fromhex('00 e1')
image[0xe100:0xe103] = bytes.fromhex('a9 76 40')  # LDA / RTI
code.extend([0, 0])
expect(0x76, 'RAM BRK vector')
# Enable I/O with both ROMs hidden, then wait for a real raster IRQ.
# Handler acknowledges VIC IRQ, increments a marker, and returns via RTI.
store(1, 0x35)
store(0xfffe, 0x10)
image[0xe110:0xe119] = bytes.fromhex('a9 01 8d 19 d0 ee 01 c0 40')
store(0xdc0d, 0x7f)
store(0xd011, 0x1b)
store(0xd012, 100)
store(0xd019, 1)
store(0xd01a, 1)
code.extend(bytes.fromhex('58 ad 01 c0 f0 fb 78'))  # CLI / LDA / BEQ / SEI
store(0xd01a, 0)
read(0xc001, 1, 'RAM raster interrupt vector')
store(0xdc0d, 0x81)
store(1, 0x37)
read(0xd020, 0xf5, 'border register preserved')
store(0xba, 0)
code.extend([0x58, 0x60])
image[0x810:0x810+len(code)] = code
with tempfile.TemporaryDirectory() as tmp:
    path = Path(tmp) / 'banks.prg'
    for base in (0x801, 0x800):
        path.write_bytes(bytes([base & 255, 8]) + image[base:])
        result = subprocess.run([root / 'ntv64', path], input='print peek(49152)\nprint 6*7\n',
                                text=True, capture_output=True, timeout=10, check=True)
        values = [int(line) for line in result.stdout.splitlines() if line.strip().isdigit()]
        assert values[-1:] == [42] and len(values) >= 2, result.stdout
        assert values[-2] == 0, checks[values[-2]-1]
        with path.open('ab') as output:
            output.write(bytes([0]))
        overflow = subprocess.run([root / 'ntv64', path], capture_output=True, timeout=5)
        assert overflow.returncode == 1 and b'tokenized' in overflow.stderr
    # A common single-line SYS stub links to its terminator. The loader
    # must restore the next-line pointer and run the code at $080D.
    path.write_bytes(bytes.fromhex('01 08 0a 08 01 00 9e 32 30 36 31 00 00 00 a9 2a 8d 00 c0 60'))
    output = subprocess.check_output([root/'ntv64', path], input='print peek(49152)\n',
                                     text=True, timeout=10)
    assert any(line.strip() == '42' for line in output.splitlines()), output
    # A stack autostart must contain both return bytes and target its own image.
    stack = bytearray(2 + 0x1fa - 0x120)
    stack[:2] = b'\x20\x01'
    stack[-2:] = b'\xff\xbf'
    for bad in (stack, stack[:-1], b'\0\x08\x01\0\0', b'\0\x08\0\x02\x08\0\0', b'\0\x08\0\0'):
        path.write_bytes(bad)
        assert subprocess.run([root / 'ntv64', path], capture_output=True, timeout=5).returncode == 1
    print(f'{len(checks)} banking checks passed for $0801 and padded $0800, returned to BASIC')
