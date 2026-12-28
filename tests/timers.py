"""Execute native CIA probes with the KERNAL banked out."""
import os
from pathlib import Path
import subprocess
import tempfile

from support import device, root

device('timers')
code = bytearray([0x78])  # SEI


def store(address, value):
    code.extend([0xa9, value, 0x8d, address & 255, address >> 8])


def sample(address, slot):
    code.extend([0xad, address & 255, address >> 8, 0x8d, slot, 0xc1])


store(1, 0x35)
for base in (0xdc00, 0xdd00):
    store(base+13, 127)
    store(base+14, 0)
    store(base+15, 0)
    sample(base+13, 10)
# Observe a running A counter through a mirrored register. NOP + LDA cost 6.
# Start in the border (line 32 or 288) so a bad line cannot delay the
# deliberately six-clock measurement. tests/raster.cxx checks stalled reads.
code.extend([0xad, 0x12, 0xd0, 0xc9, 32, 0xd0, 0xf9])
store(0xdc04, 50)
store(0xdc05, 0)
store(0xdc0e, 17)
code.append(0xea)
sample(0xdc14, 0)
store(0xdc0e, 0)
# IRQ vector $c200 and NMI vector $c210.
for addr, low in ((0xfffe, 0), (0xfffa, 16)):
    store(addr, low)
    store(addr+1, 0xc2)
# CIA2 Timer A must interrupt even under SEI.
store(0xdd04, 29)
store(0xdd05, 0)
store(0xdd0d, 129)
store(0xdd0e, 25)
code.extend([0xa2,16,0xca,0xd0,0xfd])
sample(0xdd0d, 2)
# Timer B counts three Timer A underflows, then raises CIA1 IRQ once.
store(0xdc04, 19)
store(0xdc05, 0)
store(0xdc06, 2)
store(0xdc07, 0)
store(0xdc0d, 130)
store(0xdc0f, 89)
store(0xdc0e, 17)
code.append(0x58)
code.extend([0xa2,32,0xca,0xd0,0xfd])
code.append(0x78)
sample(0xdc0f, 4)
store(0xdc0d, 127)
store(0xdd0d, 127)
store(1, 0x37)
code.append(0x60)
assert len(code)<256
code.extend(bytes(512-len(code)))
# Each handler reads its ICR, writes the result, and increments its own count.
for high, slot in ((0xdc, 3), (0xdd, 1)):
    code.extend([0xad, 13, high, 0x8d, slot, 0xc1, 0xee, slot+5, 0xc1, 0x40]+[0]*6)
with tempfile.TemporaryDirectory() as tmp:
    path = Path(tmp)/'timers.prg'
    path.write_bytes(bytes([0, 0xc0])+code)
    p = subprocess.run([root/'ntv64', path], text=True, capture_output=True,
                       input='print peek(678)\nfor i=49408 to 49416:print peek(i):next\n',
                       timeout=10, check=True)
    values = [int(s) for s in p.stdout.splitlines() if s.strip().isdigit()]
    assert values == [1, 47, 129, 0, 131, 72, 0, 1, 0, 1], (values, p.stdout)
    print('CIA timers passed: countdown, reload, cascade, IRQ and NMI')

    # The virtual user-port cable is optional. Run the same guest with
    # and without it, using mirrored SDR addresses on both chips.
    code = bytearray([0x78])
    store(1, 0x35)
    for base in (0xdc00, 0xdd00):
        store(base+13, 127)
        store(base+14, 0)
        store(base+15, 0)
    store(0xdd0c, 0x55)
    sample(0xdd0d, 3)
    store(0xdc04, 9)
    store(0xdc05, 0)
    store(0xdc0e, 0x51)
    store(0xdc1c, 0x96)
    code.extend([0xa2, 48, 0xca, 0xd0, 0xfd])
    sample(0xdd2c, 0)
    sample(0xdd0d, 1)
    sample(0xdd0d, 2)
    store(0xdc0e, 0)
    store(1, 0x37)
    code.append(0x60)
    path.write_bytes(bytes([0, 0xc0])+code)
    for linked in (0, 1):
        p = subprocess.run([root/'ntv64', path], text=True, capture_output=True,
                           env=dict(os.environ, NTV64_CIA_CABLE=str(linked)),
                           input='for i=49408 to 49410:print peek(i):next\n',
                           timeout=10, check=True)
        values = [int(s) for s in p.stdout.splitlines() if s.strip().isdigit()]
        assert values == ([0x96, 8, 0] if linked else [0x55, 0, 0]), (values, p.stdout)
    print('CIA serial cable passed with guest SDR and ICR reads')
