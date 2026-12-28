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


if __name__ == '__main__':
    with tempfile.TemporaryDirectory() as tmp:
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
    print('Host and 1541 ROM passed: save, directory, load, replace and reload on temporary disks')
