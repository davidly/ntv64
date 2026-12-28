import subprocess
import zlib
from pathlib import Path
import os

from support import device

os.chdir(Path(__file__).resolve().parents[1])
exe = str(Path.cwd() / ("ntv64.exe" if os.name == "nt" else "ntv64"))

def basic(commands, *args, **env):
    p = subprocess.run([exe, *args], input=commands, capture_output=True, env=dict(os.environ, **env),
                       text=True, timeout=8, check=True)
    assert '38911 BASIC BYTES FREE' in p.stdout and 'READY.' in p.stdout, p
    return [line.strip() for line in p.stdout.splitlines() if line.strip()]

lines = basic('print 6*7\n10 for i=1 to 3:print i*i:next\nlist\nrun\n')
assert '42' in lines and '10 FOR I=1 TO 3:PRINT I*I:NEXT' in lines, lines
assert lines[-4:] == ['1','4','9','READY.'], lines
assert 'HI DAVID' in basic('10 input "NAME";a$\n20 print "HI ";a$\nrun\ndavid\n')
assert '65' in basic('10 get a$:if a$="" then 10\n20 print asc(a$)\nrun\na\n')
assert '99' in basic('poke 49152,99:print peek(49152)\n')
assert '50' in basic('for i=1 to 50:print i:next\n')
assert '5 SQUARED IS 25' in basic('', 'hello.bas')
assert '123' in basic('print 1/0\nprint 123\n')
# A tiny tokenized 10 PRINT 6*7 listing and a corrupt backwards link.
import tempfile
with tempfile.TemporaryDirectory() as tmp:
    directory = Path(tmp) / '[NTSC]'
    directory.mkdir()
    db = directory / 'video.txt'
    source = b'10 print peek(678)\n'
    def standard(name, model='auto'):
        path = directory / name
        path.write_bytes(source)
        return basic('', path, NTV64_VIC=model, NTV64_VIDEO_DB=str(db))[-2]
    db.write_text('# personal overrides\n')
    assert standard('test.bas') == '1'
    assert standard('test (nTsC).bas') == '0'
    assert standard('test [NTSC].bas', '8565') == '1'
    assert standard('test [PAL].bas', '6567R8') == '0'
    assert standard('test [PAL] (NTSC).bas') == '1'
    crc = zlib.crc32(source)
    db.write_text(f'1 {crc:08x} PAL\n{len(source)} {crc:08x} NTSC # test\n')
    assert standard('renamed [PAL].bas') == '0'
    assert standard('renamed.bas', '6569') == '1'
    db.write_text(f'{len(source)} {crc:08x} PAL\n')
    assert standard('renamed [NTSC].bas') == '1'
    print('KERNAL PAL/NTSC detection and override precedence passed')
    path = Path(tmp) / 'test.PRG'
    data = bytes.fromhex('01 08 0a 08 0a 00 99 36 ac 37 00 00 00')
    path.write_bytes(data)
    assert '42' in basic('',str(path))
    # LDA #42 / STA $C100 / RTS, loaded and invoked at $C000.
    path.write_bytes(bytes.fromhex('00 c0 a9 2a 8d 00 c1 60'))
    assert '42' in basic('print peek(49408)\n',str(path))
    for bad in [bytes.fromhex('ff cf ea 60'), data[:1], data[:-1], data[:2]+bytes([1,8])+data[4:], bytes(65536)]:
        path.write_bytes(bad)
        p = subprocess.run([exe,str(path)],input='',text=True,capture_output=True,timeout=3)
        assert p.returncode==1 and 'tokenized' in p.stderr, p
print('C64 BASIC smoke tests passed.')

device('cycles', 'mos6502.cxx', defines=('TEST_6502',))
