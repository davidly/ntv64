"""Exercise the stock BASIC and machine-code interfaces to device 8."""
from pathlib import Path
import os
import subprocess
import tempfile

from support import build, monitor, root, workspace
from support import run as execute

work = tempfile.TemporaryDirectory()
disk = Path(work.name)/'sample.d64'
original = (root/'games/games.d64').read_bytes()
disk.write_bytes(original)


def run(*args, commands='', fail=False, drive=False):
    result = subprocess.run([root/'ntv64', *args], input=commands, text=True,
                            capture_output=True, timeout=15,
                            env=dict(os.environ, NTV64_1541=str(int(drive))))
    assert result.returncode == int(fail), result
    return result.stderr if fail else result.stdout


# Exercise both ROMs without any host LOAD, SAVE or channel interception.
text = run(disk, drive=True, commands='load "$",8\nlist\n')
assert 'NTV64 GAMES' in text and '173 BLOCKS FREE.' in text, text
text = run(disk, drive=True, commands='load "rocket",8,1\nprint peek(49152)\n')
assert ' 76 ' in text and 'ERROR' not in text, text
physical = Path(work.name)/'drive.d64'
physical.write_bytes(original)
text = run(physical, drive=True, commands='10 open 15,8,15\n20 input#15,e,e$,t,s:print e;e$\n'
           '30 close 15\nsave "try",8\nrun\n')
assert ' 0 OK' in text, text
assert physical.read_bytes() == original
assert physical.with_suffix('.saves.d64').is_file()
assert '"TRY"' in run(physical, commands='load "$",8\nlist\n')
assert '20 INPUT#15' in run(physical, drive=True, commands='load "try",8\nlist\n')
text = run(physical, drive=True, commands='10 print 43210\nsave "@0:try",8\n')
assert 'ERROR' not in text, text
assert '43210' in run(physical, drive=True, commands='load "try",8\nrun\n')
assert '43210' in run(physical,'try')

# A 5,550-byte SEQ crosses a track boundary. Read it back independently
# through the host interface and compare every record.
record = 'ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789'
text = run(physical, drive=True, commands=f'''10 open 2,8,2,"bulk,s,w"
20 for i=1 to 150:print#2,"{record}":next
30 close 2:open 15,8,15
40 input#15,e,e$,t,s:print e;e$:close 15
run
''')
assert ' 0 OK' in text, text
text = run(physical, commands='''10 open 2,8,2,"bulk,s,r"
20 for i=1 to 150:input#2,a$:print a$:next
30 close 2
run
''')
assert text.count(record)==150 and 'ERROR' not in text, text
assert physical.read_bytes() == original

text = run(disk, commands='load "$",8\nlist\n')
for name in ('NTV64 GAMES', 'SCROLL', 'SHOOTER', 'SHOOTER15', 'BITMAP',
             'SNAKE', 'ROCKET', '2048', '173 BLOCKS FREE.'):
    assert name in text, text
text = run(disk, commands='load "$0:sh*",8\nlist\n')
assert 'SHOOTER15' in text and 'SCROLL' not in text
text = run(disk, commands='load "0:r?cket",8,1\nverify "rocket",8,1\npoke 49152,0\nverify "rocket",8,1\n')
assert 'OK' in text and text.count('?VERIFY') == 1, text
assert '10 SYS2064' in run(disk, commands='load "*",8\nlist\n')
assert 'FILE NOT FOUND' in run(disk, commands='load "missing",8\n')
assert 'DEVICE NOT PRESENT' in run(disk, commands='load "$",9\n')
# Save and replace a multi-sector program, then grow the directory.
saved = disk.with_suffix('.saves.d64')
listing = ''.join(f'{10+i} rem ' + 'a'*55 + '\n' for i in range(10))
run(disk, commands=listing+'100 print 12345\nsave "test",8\n')
assert saved.stat().st_size == len(original)
assert '12345' in run(disk, 'test')
before = saved.read_bytes()
assert 'ERROR' in run(disk, commands='10 print 456\nsave "test",8\n')
assert saved.read_bytes() == before
run(disk, commands='10 print 67890\nsave "@0:test",8\n')
assert '67890' in run(disk, 'test')
run(disk, commands='10 open 2,8,2,"score,s,w"\n20 print#2,"chapter five"\n30 close 2\nrun\n')
assert 'CHAPTER FIVE' in run(disk, commands='10 open 2,8,2,"score,s,r"\n20 input#2,a$:print a$\n30 close 2\nrun\n')
directory = run(disk, commands='load "$",8\nlist\n')
assert '171 BLOCKS FREE' in directory and 'SEQ' in directory and directory.count('"TEST"')==1, directory
assert '67890' in run(saved,'test')
assert disk.read_bytes() == original

def scratch(name):
    return run(disk, commands=f'10 open 15,8,15,"{name}"\n'
               '20 input#15,e,e$,t,s:print e;e$;t;s\n30 close 15\nrun\n')


before = saved.read_bytes()
assert '33 SYNTAX ERROR' in scratch('s0:t*')
assert saved.read_bytes() == before
assert '1 FILES SCRATCHED 1  0' in scratch('s0:test')
assert '1 FILES SCRATCHED 0  0' in scratch('s:test')
directory = run(disk, commands='load "$",8\nlist\n')
assert '"TEST"' not in directory and '172 BLOCKS FREE' in directory, directory
assert disk.read_bytes() == original

# Interleaved GET# reads must preserve each PRG's address bytes and offset.
text = run(disk, commands='''10 open 2,8,2,"rocket,p,r":open 3,8,3,"scroll,p,r"
20 get#2,a$:get#3,b$:get#2,c$
30 print asc(a$+chr$(0));asc(b$);asc(c$)
40 close 2:close 3:print peek(152)
run
''')
assert '0  1  192' in text and 'ERROR' not in text and ' 0 ' in text.split('192')[-1], text
assert disk.read_bytes() == original
assert 'cannot read' in run(disk, 'missing', fail=True)

with tempfile.TemporaryDirectory() as tmp:
    path = Path(tmp)/'test.D64'
    directory = 358*256
    for size in (683, 768, 802):
        for width in (256, 257):
            path.write_bytes(original.ljust(size*width, b'\x01'))
            assert 'ROCKET' in run(path, commands='load "$",8\nlist\n')
    path.write_bytes(original[:-1])
    assert 'invalid D64' in run(path, fail=True)
    damaged = bytearray(original)
    damaged[directory:directory+2] = bytes([18, 1])
    # Data sides and protected disks need not have a CBM directory. Mount
    # them, list the entries before the damage and refuse host saves.
    for link in (bytes([18, 1]), bytes([18, 200]), bytes([7, 3])):
        damaged[directory:directory+2] = link
        path.write_bytes(damaged)
        text = run(path, commands='10 a=1\nsave "new",8\nload "$",8\nlist\n')
        assert 'ROCKET' in text and 'DEVICE NOT PRESENT' in text, text
        assert not path.with_suffix('.saves.d64').exists()
    # A PRG aimed at $D800 reaches color RAM, as with the KERNAL's stores.
    colors = bytearray(original)
    track, sector = colors[directory+3:directory+5]
    assert track <= 17
    offset = ((track-1)*21+sector)*256
    colors[offset:offset+6] = bytes([0, 5, 0, 0xd8, 0x25, 0x07])
    path.write_bytes(colors)
    text = run(path, commands='1 if a=0 then a=1:load "scroll",8,1\n'
               '2 print "c"peek(55296)and15;peek(55297)and15;peek(54297)\nrun\n')
    assert 'C 5  7  255' in text, text  # POTX floats high without paddles
    damaged = bytearray(original)
    for link in (bytes([42, 0]), bytes([1, 0]), bytes([0, 0])):
        damaged[directory+3:directory+5] = bytes([1, 0])
        damaged[:2] = link
        path.write_bytes(damaged)
        assert 'FILE NOT FOUND' in run(path, commands='load "scroll",8\n')
    # Add a one-sector SYS launcher that uses SETNAM, SETLFS, LOAD to
    # fetch ROCKET from the same disk at its original $c000 address.
    # The launcher reports the first byte and returned X/Y through BASIC.
    data = bytearray(original)
    launcher = bytes.fromhex(
        '01 08 0b 08 0a 00 9e 32 30 36 34 00 00 00 00 00 00 '
        'a9 06 a2 40 a0 08 20 bd ff a9 01 a2 08 a0 01 20 ba ff '
        'a9 00 20 d5 ff 8e 00 0c 8c 01 0c 60')
    launcher = launcher.ljust(0x840-0x801+2, b'\0') + b'ROCKET'
    # Reuse the first sector of SCROLL, which this test does not need.
    track, sector = data[directory+3:directory+5]
    assert track <= 17
    offset = ((track-1)*21+sector)*256
    for program in (launcher, b'\0\x08\0'+launcher[2:]):
        data[offset:offset+2+len(program)] = bytes([0,len(program)+1])+program
        path.write_bytes(data)
        text = run(path, 'sc*', commands='print peek(49152);peek(3072)+256*peek(3073)\n')
        assert '76  51378' in text, text
        text = run(path, commands='load "scroll",8,1\nrun\nprint peek(49152)\n')
        assert ' 76 ' in text and 'ERROR' not in text, text
print('D64 directory, LOAD, VERIFY, secondary file, malformed images and persistent saves and original preservation passed')

with workspace() as tmp:
    execute(build(tmp, 'disk', 'tests/disk.cxx'), tmp)
with monitor('SCROLL', 'DISK') as launch:
    launch('games/games.d64')
