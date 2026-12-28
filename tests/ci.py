"""Compile both frontends and test devices in an isolated, firmware-free tree."""
import argparse
import hashlib
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys

from support import add_jobs, workers, build, device, frontends, root, run, windows, workspace


def copy_sources():
    for pattern in ('*.cxx', '*.hxx', 'm.*', 'build-roms.py', 'monitor/*.hxx',
                    'monitor/m.sh', 'launcher/*.hxx', 'launcher/*.cxx',
                    'tests/*.hxx', 'tests/*.cxx'):
        for src in root.glob(pattern):
            if src.name == 'roms.hxx':
                continue
            dest = src.relative_to(root)
            dest.parent.mkdir(exist_ok=True)
            shutil.copy2(src, dest)


def check(jobs):
    # Never read local firmware or overwrite a runnable emulator in CI.
    copy_sources()
    Path('roms').mkdir()
    with open('roms/SHA256', 'w') as manifest:
        for name, size in [('basic',8192), ('kernal',8192), ('chargen',4096), ('dos1541',16384)]:
            path = Path('roms', name + '-blank.bin')
            data = bytes(size)
            if name == 'kernal':
                # Original 6510 echo probe. Poll the GETIN host hook, echo one
                # byte through CHROUT and stop at the input prompt on CR.
                data = bytearray(size)
                data[0x1ffc:0x1ffe] = bytes.fromhex('00 e0')  # reset vector
                for addr, code in [
                    (0xe000, 'a9 03 85 9a 4c 3e f1'),  # select screen output
                    (0xf13e, 'a5 c6 f0 fc ad 77 02 4c ca f1'),
                    (0xf1ca, 'a2 00 86 c6 c9 0d f0 03 4c 3e f1 4c cd e5'),
                ]:
                    probe = bytes.fromhex(code)
                    offset = addr - 0xe000
                    data[offset:offset+len(probe)] = probe
            path.write_bytes(data)
            print(hashlib.sha256(data).hexdigest(), path.as_posix(), file=manifest)
    tree = Path.cwd()
    # Generate the synthetic header before any parallel compiler reads it.
    run(sys.executable, tree / 'build-roms.py', cwd=tree)
    with workers(jobs) as submit:
        submit(check_frontends, tree)

        # Resolve every include and source against the isolated tree.
        def test(name, *extra, **options):
            submit(device, name, *extra, tree=tree, **options)

        test('keyboard', 'mos6502.cxx', sdl=True,
             defines=('MONITOR', 'TEST_KEYBOARD', 'NTV64_NO_FIRMWARE'))
        test('cycles', 'mos6502.cxx', defines=('TEST_6502',))
        test('timers')
        test('via')
        test('sid')
        test('endurance', 'mos6502.cxx', sdl=True,
             defines=('MONITOR', 'TEST_ENDURANCE', 'NTV64_NO_FIRMWARE'))
        test('sprites')
        test('cartridge', 'mos6502.cxx', defines=('NTV64_NO_FIRMWARE',), sdl=True)
        test('raster', 'mos6502.cxx', defines=('NTV64_NO_FIRMWARE',), sdl=True)


def check_frontends(tree):
    frontends(tree)
    if windows:
        run(tree / 'launcher/launcher.exe', '--smoke', cwd=tree)
    else:
        with workspace() as tmp:
            launcher = build(tmp, 'launcher', 'launcher/launcher.cxx', tree=tree, sdl=True)
            run(launcher, '--smoke', cwd=tree)
    command = tree / ('ntv64.exe' if windows else 'ntv64')
    run(command, '--help', cwd=tree)
    output = subprocess.check_output([command], input='ab42\n', text=True, timeout=10)
    if output != 'AB42\n':
        raise RuntimeError(f'GETIN pipe echo mismatch: {output!r}')
    print('GETIN pipe input passed')

    monitor = tree / 'monitor' / ('monitor.exe' if windows else 'monitor')
    for model, standard, extra, clocks, hz, checksum in (
        ('6569', 'PAL', '0', 9828000, 985248, '9c73432f'),
        # The benchmark reads D012. On the first clock of line zero
        # the 6567R8 still returns the low byte of line 262.
        ('6567R8', 'NTSC', '1', 8547500, 1022727, 'ec072ff1'),
    ):
        env = dict(os.environ, NTV64_VIC=model, NTV64_1541=extra, NTV64_PAL=extra,
                   SDL_VIDEODRIVER='invalid', SDL_AUDIODRIVER='invalid')
        output = subprocess.check_output([monitor, '--benchmark'], env=env, text=True, timeout=60)
        print(output, end='')
        state = 'on' if extra == '1' else 'off'
        match = re.fullmatch(
            rf'Monitor benchmark \({standard}, 1541 {state}, PAL filter {state}, headless\)\n'
            rf'500 frames, {clocks} clocks, checksum {checksum} in ([0-9.]+) s\n'
            r'([0-9.]+) MHz, ([0-9.]+) FPS, ([0-9.]+)% of real time\n', output)
        if not match:
            raise RuntimeError(f'Unexpected benchmark result: {output!r}')
        elapsed, mhz, fps, percent = map(float, match.groups())
        # Allow for rounding of the printed measurements, with no speed threshold.
        if (elapsed <= 0 or abs(mhz * 1e6 * elapsed / clocks - 1) > .01 or
                abs(fps * elapsed / 500 - 1) > .01 or
                abs(percent * hz * elapsed / (100 * clocks) - 1) > .01):
            raise RuntimeError(f'Inconsistent benchmark rates: {output!r}')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    add_jobs(parser)
    args = parser.parse_args()
    os.environ.update(SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy')
    with workspace() as tmp:
        os.chdir(tmp)
        try:
            check(args.jobs)
        finally:
            os.chdir(root)
