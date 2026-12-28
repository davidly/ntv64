"""Long, opt-in checks. Only use local games and personal GEOS disks."""
import argparse
import os
import shutil
import subprocess
import sys
from pathlib import Path

from drive import blank_disk
from support import build, root, run, script, windows, workspace


def rom_saves(exe, folder, count):
    original = blank_disk()
    disks = [folder / f'rom{slot}.d64' for slot in range(2)]
    for path in disks:
        path.write_bytes(original)

    def command(path, backend, text):
        result = subprocess.run([exe, path], input=text, text=True, timeout=60,
                                capture_output=True, check=True, cwd=folder,
                                env=dict(os.environ, NTV64_1541=str(backend)))
        if 'ERROR' in result.stdout:
            raise RuntimeError(result.stdout)
        return result.stdout.splitlines()

    for i in range(count):
        path = disks[i % 2]
        value = str(10000+i)
        name = 'slot' if i < 2 else '@0:slot'
        command(path, 1, f'10 print {value}\nsave "{name}",8\n')
        for backend in (0, 1):
            lines = command(path, backend, 'load "slot",8\nrun\n')
            if value not in (line.strip() for line in lines):
                raise RuntimeError(f'Save {i} on backend {backend} failed {lines}')
        if path.read_bytes() != original:
            raise RuntimeError(f'Original disk changed at save {i}')
    print(count, '1541 ROM saves reloaded by both backends', flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--cycles', type=int, default=5000000000, help='dual-CPU timing test length')
    parser.add_argument('--games', action='store_true', help='run three local games')
    parser.add_argument('--frames', type=int, default=1000000, help='additional frames per game')
    parser.add_argument('--saves', type=int, default=0, help='additional saves using the drive ROM')
    parser.add_argument('--geos', help='local GEOS64.ZIP to exercise five times')
    parser.add_argument('--sanitize', action='store_true', help='enable ASan and UBSan on Unix')
    args = parser.parse_args()
    if args.frames <= 0 or args.frames % 200 or args.frames > 2000000000 or args.saves < 0:
        parser.error('use a positive multiple of 200 frames up to two billion and nonnegative saves')
    if args.sanitize and windows:
        parser.error('--sanitize requires a Unix compiler supporting ASan and UBSan')
    if not 0 < args.cycles <= 1000000000000:
        parser.error('specify between 1 and 10^12 cycles')
    script('build-roms.py')
    flags = ('-O1', '-g', '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
             '-fno-sanitize-recover=all') if args.sanitize else ()
    defines = ('TEST_ENDURANCE', 'MONITOR')
    with workspace() as folder:
        # SDL2-compat loads SDL3 dynamically. With ASan on macOS the
        # executable directory is a reliable search location.
        if args.sanitize and sys.platform == 'darwin' and shutil.which('brew'):
            result = subprocess.run(['brew', '--prefix', 'sdl3'], capture_output=True, text=True)
            library = Path(result.stdout.strip()) / 'lib/libSDL3.dylib'
            if result.returncode == 0 and library.is_file():
                (folder/library.name).symlink_to(library)
        original = blank_disk()
        (folder/'platter.d64').write_bytes(original)
        platter = build(folder, 'platter', 'tests/platter.cxx', defines=('TEST_ENDURANCE',), flags=flags)
        run(platter, cwd=folder, timeout=None)
        for name in ('platter.d64', 'swapA.d64', 'swapB.d64'):
            if (folder/name).read_bytes() != original:
                raise RuntimeError(f'Original disk {name} changed')
        timing = build(folder, 'timing', 'tests/endurance.cxx', 'mos6502.cxx', sdl=True,
                       defines=defines, flags=flags)
        run(timing, str(args.cycles), cwd=folder, timeout=None, NTV64_MUTE='1')
        if args.saves:
            cli = build(folder, 'ntv64', 'ntv64.cxx', 'mos6502.cxx', sdl=True, flags=flags)
            rom_saves(cli, folder, args.saves)
        if args.games:
            games = build(folder, 'extras', 'tests/extras.cxx', 'mos6502.cxx',
                          defines=defines, sdl=True, flags=flags)
            media = folder / 'games/extras'
            media.mkdir(parents=True)
            for name in ('TinyBubbles.d64', 'panik_boom.prg', 'sfirehawk64.prg'):
                shutil.copyfile(root/'games/extras'/name, media/name)
                run(games, Path(name).stem, cwd=folder, NTV64_MUTE='1', NTV64_ENDURANCE=str(args.frames),
                    NTV64_1541='0', timeout=None)
    if args.geos:
        for _ in range(5):
            script('tests/geos.py', args.geos, timeout=None)


if __name__ == '__main__':
    main()
