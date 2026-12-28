"""Exchange a BASIC program between the KERNAL traps and the real 1541 ROM."""
from pathlib import Path
import os
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
exe = root / ('ntv64.exe' if os.name == 'nt' else 'ntv64')


def blank_disk():
    # Standard 35-track BAM. Only the BAM and first directory block are in use.
    image = bytearray(683 * 256)
    bam = memoryview(image)[17 * 21 * 256:]
    bam[:4] = bytes([18, 1, 65, 0])
    for track in range(1, 36):
        sectors = 21 if track <= 17 else 19 if track <= 24 else 18 if track <= 30 else 17
        used = 2 if track == 18 else 0
        bits = (1 << sectors) - (1 << used)
        bam[4*track] = sectors - used
        bam[4*track+1:4*track+4] = bits.to_bytes(3, 'little')
    bam[144:171] = b'NTV64'.ljust(18, b'\xa0') + b'64\xa02A' + b'\xa0'*4
    bam[256:258] = bytes([0, 255])
    return image


def run(disk, drive, commands):
    p = subprocess.run([exe, disk], input=commands, capture_output=True, text=True,
                       env=dict(os.environ, NTV64_1541=str(drive)), timeout=20, check=True)
    assert 'ERROR' not in p.stdout, (drive, commands, p.stdout, p.stderr)
    return p.stdout


def read_track(track):
    """Run a custom GCR reader in drive RAM via the CBM DOS command channel."""
    # $0500. Enable byte-ready on SO, then step from the directory
    # at track 18. Select the density zone via PB5 and PB6.
    assert track != 18
    zone = sum(track <= end for end in (17, 24, 30))
    step = 1 if track > 18 else 3
    payload = bytes([0x78, 0xa9, 0xee, 0x8d, 0x0c, 0x1c, 0xa2, int(2*abs(track-18))])
    payload += bytes.fromhex(
        f'ad 00 1c 18 69 {step:02x} 29 03 09 {4+32*zone:02x} 8d 00 1c '  # step motor
        'a0 00 88 d0 fd ca d0 eb '  # allow 1.28 ms before changing phase
        '2c 00 1c 30 fb 2c 00 1c 10 fb b8 50 fe a2 00 '              # wait for sync to end
        'ad 01 1c 9d 00 06 e8 e0 05 f0 05 b8 50 fe d0 f0 '  # five bytes to $0600
        'ad 00 06 c9 55 d0 da 58 60')                       # skip sector headers
    lines = ['open15,8,15']
    for offset in range(0, len(payload), 20):
        chunk = payload[offset:offset+20]
        lines += [f'a$="m-w"+chr$({offset})+chr$(5)+chr$({len(chunk)})',
                  f'fori=1to{len(chunk)}:readv:a$=a$+chr$(v):next:print#15,a$',
                  'data '+','.join(map(str, chunk))]
    lines += ['print#15,"m-e"chr$(0)chr$(5)', 'print#15,"m-r"chr$(0)chr$(6)chr$(5)',
              'fori=1to5:get#15,a$:print asc(a$+chr$(0)):next', 'close15']
    return ''.join(f'{i} {line}\n' for i, line in enumerate(lines, 1)) + 'run\n'


def raw_image(image):
    """Encode standard sectors independently, then rotate by three bits."""
    import struct
    from functools import reduce
    from operator import xor
    codes = [10, 11, 18, 19, 14, 15, 22, 23, 9, 25, 26, 27, 13, 29, 30, 21]

    def encode(block):
        bits = ''.join(f'{codes[int(c,16)]:05b}' for c in block.hex())
        return b'\xff'*5 + int(bits, 2).to_bytes(len(bits)//8, 'big')

    result = bytearray(b'GCR-1541' + struct.pack('<BBH', 0, 84, 7928) + bytes(84*8))

    def add(index, data, speed):
        struct.pack_into('<I', result, 12+4*index, len(result))
        result.extend(struct.pack('<H', len(data)) + data)
        struct.pack_into('<I', result, 12+4*(84+index), speed)

    pos = 0
    id1, id2 = image[357*256+162:357*256+164]
    for t in range(1, 36):
        zone = sum(t <= n for n in (17, 24, 30))
        track = bytearray()
        for s in range((17, 18, 19, 21)[zone]):
            block = image[pos:pos+256]
            pos += 256
            track += encode(bytes([8, t^s^id1^id2, s, t, id2, id1, 15, 15])) + b'\x55'*9
            track += encode(b'\x07'+block+bytes([reduce(xor, block), 0, 0])) + b'\x55'*8
        track = track.ljust((6250, 6666, 7142, 7692)[zone], b'\x55')
        rotated = bytes(((a<<3)&255) | (b>>5) for a,b in zip(track, track[1:]+track[:1]))
        add(2*t-2, rotated, zone)
    # Track 35.5 has no sector headers. Its sync straddles the index.
    add(69, bytes.fromhex('ff ff 55 e4 97 e9 d2') + b'\x55'*6239 + b'\xff'*3, len(result)+2+6249)
    result.extend(bytes(1563))
    return result


def raw_tests(folder):
    source = folder / 'source.d64'
    source.write_bytes(blank_disk())
    run(source, 0, '10 print 12345\nsave "probe",8\n')
    image = raw_image(source.with_suffix('.saves.d64').read_bytes())
    disk = folder / 'raw.G64'
    disk.write_bytes(image)
    listing = run(disk, 0, 'load "$",8\nlist\n')
    assert '"PROBE"' in listing and '663 BLOCKS FREE.' in listing, listing
    assert '12345' in run(disk, 0, 'load "probe",8\nrun\n').split()
    result = run(disk, 1, read_track(35.5))
    raw = bytes(int(x) for x in result.splitlines() if x.strip().isdigit())
    assert raw == bytes.fromhex('55 e4 97 e9 d2'), result
    # The drive-side reader sees the separator pulse in $42, even
    # though the image contains the original four-zero run unchanged.
    irregular = bytearray(image)
    offset = int.from_bytes(image[12+4*69:16+4*69], 'little') + 4
    irregular[offset:offset+5] = bytes.fromhex('55 49 45 42 55')
    unusual = folder / 'irregular.g64'
    unusual.write_bytes(irregular)
    result = run(unusual, 1, read_track(35.5))
    raw = bytes(int(x) for x in result.splitlines() if x.strip().isdigit())
    assert raw == bytes.fromhex('55 49 45 46 55') and unusual.read_bytes() == irregular, result
    status = run(disk, 1, '10 print 5\nsave "a",8\nnew\n10 open15,8,15\n'
                 '20 input#15,e,e$,t,s:print e;e$\n30 close15\nrun\n')
    assert '26 WRITE PROTECT ON' in status and disk.read_bytes() == image, status
    for bad in (image[:11], image[:-1], image[:12]+b'\xff'*4+image[16:]):
        disk.write_bytes(bad)
        p = subprocess.run([exe, disk], input=b'', capture_output=True, timeout=10)
        assert p.returncode and b'invalid or unsupported G64' in p.stderr, p.stderr
    print('G64 shifted sectors, half-track, write protection and malformed images passed')


def error_tests(folder):
    # Mark track 17 so the ROM cannot find a neighboring sync/header
    # during retries. Request a block through the DOS command channel.
    commands = ('10 open15,8,15:open2,8,2,"#"\n'
                '20 print#15,"u1:2 0 17 16"\n'
                '30 input#15,e,e$,t,s:print e;e$;t;s\n'
                '40 close2:close15\nrun\n')
    disk = folder / 'errors.d64'
    for code, status in ((1, 0), (2, 20), (3, 21), (4, 22), (5, 23), (9, 27), (11, 29)):
        errors = bytearray([1]*683)
        errors[16*21:17*21] = bytes([code])*21
        image = blank_disk() + errors
        disk.write_bytes(image)
        p = subprocess.run([exe, disk], input=commands, capture_output=True, text=True,
                           env=dict(os.environ, NTV64_1541='1'), timeout=20, check=True)
        expected = '0 OK 0 0' if not status else ('29 DISK ID MISMATCH 17 16'
                    if status == 29 else f'{status} READ ERROR 17 16')
        assert expected in [' '.join(line.split()) for line in p.stdout.splitlines()], (code, p.stdout)
        assert disk.read_bytes() == image and not disk.with_suffix('.saves.d64').exists()
    print('1541 ROM returned DOS errors 20, 21, 22, 23, 27 and 29 for recorded faults')


def format_tests(folder):
    # Exercise the real ROM formatter on a nonempty save copy with a
    # recorded read error. Check the result through both disk backends.
    disk = folder / 'format.d64'
    original = blank_disk() + bytes([5]) + bytes([1])*682
    disk.write_bytes(original)
    run(disk, 0, '10 print 42\nsave "old",8\n')
    command = ('10 open15,8,15,"n0:startup,ab"\n'
               '20 input#15,e,e$,t,s:print e;e$\n30 close15\nrun\n')
    status = run(disk, 1, command)
    assert '0 OK' in status, status
    saved = disk.with_suffix('.saves.d64').read_bytes()
    assert len(saved) == len(original) and saved[683*256:] == bytes([1])*683
    for backend in (0, 1):
        listing = run(disk, backend, 'load "$",8\nlist\n')
        assert '"STARTUP' in listing and 'AB 2A' in listing, listing
        assert '664 BLOCKS FREE.' in listing and '"OLD"' not in listing, listing
    run(disk, 1, '10 print 98765\nsave "fresh",8\n')
    assert '98765' in run(disk, 0, 'load "fresh",8\nrun\n').split()
    assert disk.read_bytes() == original
    print('1541 full format, disk ID, error reset, remount and save passed')


def loader_tests(folder):
    # The uploaded reader must catch five consecutive byte-ready pulses
    # at 26, 28, 30 and 32 clocks per byte, on either side of track 18.
    image = blank_disk()
    groups = {17: '55 d6 b7 e9 d2', 19: '55 d7 37 e9 d2',
              25: '55 d7 97 e9 d2', 31: '55 d7 57 e9 d2'}
    offset = 0
    for track in range(1, 36):
        count = 21 if track <= 17 else 19 if track <= 24 else 18 if track <= 30 else 17
        for _ in range(count):
            if track in groups:
                image[offset:offset+3] = bytes([track, 0x5a, 0x42])
            offset += 256
    for ext, data in [('d64', image), ('g64', raw_image(image))]:
        disk = folder / f'loader.{ext}'
        disk.write_bytes(data)
        for track, group in groups.items():
            result = run(disk, 1, read_track(track))
            raw = bytes(int(x) for x in result.splitlines() if x.strip().isdigit())
            assert raw == bytes.fromhex(group), (track, ext, raw.hex(), result)
        assert disk.read_bytes() == data
    print('Uploaded 1541 reader passed all four D64 and G64 density zones')


def geometry_tests(folder):
    # First GCR group encodes the data marker $07, track, $5a and $42.
    expected = {35: '55 e5 37 e9 d2', 40: '55 e4 97 e9 d2', 42: '55 e5 a7 e9 d2'}
    for track, group in expected.items():
        for errors in (False, True):
            image = blank_disk() + bytes((track-35)*17*256)
            for offset in range(len(image)-17*256, len(image), 256):
                image[offset:offset+3] = bytes([track, 0x5a, 0x42])
            if errors:
                image.extend(bytes([1])*(len(image)//256))
            disk = folder / f'outer{track}-{errors}.d64'
            disk.write_bytes(image)
            result = run(disk, 1, read_track(track))
            raw = bytes(int(x) for x in result.splitlines() if x.strip().isdigit())
            assert raw == bytes.fromhex(group), (track, errors, raw, result)
            if track > 35:
                assert '664 BLOCKS FREE.' in run(disk, 1, 'load "$",8\nlist\n')
                status = run(disk, 1, '10 print 5\nsave "a",8\nnew\n10 open15,8,15\n'
                             '20 input#15,e,e$,t,s:print e;e$\n30 close15\nrun\n')
                assert '26 WRITE PROTECT ON' in status, status
            assert disk.read_bytes() == image and not disk.with_suffix('.saves.d64').exists()
    print('1541 uploaded GCR reader passed on tracks 35, 40 and 42 with and without error bytes')


def directory_tests(folder):
    original = blank_disk()
    for writer in (0, 1):
        disk = folder / f'chain{writer}.d64'
        disk.write_bytes(original)
        # The ninth file needs a second directory sector. Keep the
        # last file there while deleting all entries in the first.
        run(disk, writer, ''.join(f'10print {i}\nsave "test{i}",8\n' for i in range(10)))
        listing = run(disk, 1-writer, 'load "$",8\nlist\n')
        assert listing.count('"TEST') == 10 and '654 BLOCKS FREE.' in listing, listing
        status = run(disk, 1, '10 open15,8,15\n20 print#15,"r:new=test9"\n'
                     '30 input#15,e,e$,t,s:print e;e$\n40 print#15,"s:test?"\n'
                     '50 input#15,e,e$,t,s:print e;e$;t\n60 close15\nrun\n')
        assert '0 OK' in status and '1 FILES SCRATCHED 9' in status, status
        listing = run(disk, 0, 'load "$",8\nlist\n')
        assert '663 BLOCKS FREE.' in listing and '"TEST' not in listing, listing
        assert '9' in run(disk, 0, 'load "new",8\nrun\n').split()
        run(disk, 0, '10print 9876\nsave "@0:new",8\n')
        assert '9876' in run(disk, 1, 'load "new",8\nrun\n').split()
        assert disk.read_bytes() == original
    print('Chained directories, rename, wildcard scratch and replacement passed')


def warm_tests(folder):
    from support import build, run as execute
    probe = build(folder, 'warmdrive', 'tests/warmdrive.cxx', 'mos6502.cxx', sdl=True)
    program = ''.join(f'{n}rem' + 'X'*54 + '\n' for n in range(1, 9))
    for model in ('6569', '6567R8'):
        image = folder / f'warm{model}.d64'
        image.write_bytes(blank_disk())
        run(image, 0, program + 'save "probe",8\n')
        execute(probe, image, NTV64_1541='1', NTV64_MUTE='1', NTV64_VIC=model)
        listing = run(image, 0, 'load "$",8\nlist\n')
        assert '"PROBE"' in listing and '"RECOVERED"' in listing and 'PARTIAL' not in listing, listing
        assert image.read_bytes() == blank_disk()


def platter_tests(tmp):
    from support import device
    platter = Path(tmp) / 'platter.d64'
    platter.write_bytes(blank_disk())
    device('platter', cwd=tmp)
    for image in ('platter.d64', 'swapA.d64', 'swapB.d64'):
        assert (Path(tmp) / image).read_bytes() == blank_disk()


def exchange_tests(tmp):
    original = blank_disk()
    for writer in (0, 1):
        disk = Path(tmp) / f'drive{writer}.d64'
        disk.write_bytes(original)
        # Verify the selected backend before any command clears its startup status.
        status = run(disk, writer, '10 open 15,8,15\n20 input#15,e,e$,t,s:print e;e$\n30 close 15\nrun\n')
        expected = '73 CBM DOS V2.6 1541' if writer else '0 OK'
        assert expected in (line.strip() for line in status.splitlines()), status
        run(disk, writer, '10 print 6*7\nsave "probe",8\n')
        saved = disk.with_suffix('.saves.d64')
        assert saved.stat().st_size == len(original)
        directory = run(disk, 1-writer, 'load "$",8\nlist\n')
        assert '"PROBE"' in directory and '663 BLOCKS FREE.' in directory, directory
        result = run(disk, 1-writer, 'load "probe",8\nrun\n')
        assert '42' in result.split(), result
        run(disk, 1-writer, '10 print 7*9\nsave "@0:probe",8\n')
        result = run(disk, writer, 'load "probe",8\nrun\n')
        assert '63' in result.split(), result
        assert disk.read_bytes() == original
        # A D64 sector has 254 payload bytes. Four tokenized REMs,
        # one PRINT, the load address and final link total 254 bytes.
        for delta in (-1, 0, 1):
            edge = Path(tmp) / f'edge{writer}_{delta}.d64'
            edge.write_bytes(original)
            lines = ''.join(f'{n}rem' + 'A'*(54 + (delta if n == 1 else 0)) + '\n'
                            for n in range(1, 5))
            run(edge, writer, lines + '5print1234\nsave "edge",8\n')
            data = edge.with_suffix('.saves.d64').read_bytes()
            entry = 17*21*256 + 258
            assert int.from_bytes(data[entry+28:entry+30], 'little') == (2 if delta > 0 else 1)
            loaded = run(edge, 1-writer, 'load "edge",8\nrun\n')
            assert '1234' in loaded.split() and edge.read_bytes() == original
    print('Cross-backend saves passed at 253, 254 and 255 bytes')
    print('Host and 1541 ROM passed: save, directory, load, replace and reload on temporary disks')


def isolated(test):
    with tempfile.TemporaryDirectory() as tmp:
        test(Path(tmp))


def schedule(submit):
    # Share the runner's limit. Each group owns its media and save overlays.
    for test in (platter_tests, warm_tests, format_tests, loader_tests, raw_tests,
                 geometry_tests, error_tests, directory_tests, exchange_tests):
        submit(isolated, test)


if __name__ == '__main__':
    import argparse
    from support import add_jobs, workers
    parser = argparse.ArgumentParser(description=__doc__)
    add_jobs(parser)
    with workers(parser.parse_args().jobs) as submit:
        schedule(submit)
