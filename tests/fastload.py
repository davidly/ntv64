"""Exercise external Krill or Bitfire loaders with disposable disks."""
import argparse
import hashlib
import os
from pathlib import Path

from drive import blank_disk, raw_image
from support import build, run, workspace


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('loader', choices=['krill', 'bitfire'])
    parser.add_argument('folder', type=Path, help='LEST krill directory or Bitfire root')
    parser.add_argument('--programs', type=Path, nargs=3, help='three local PRG payloads')
    args = parser.parse_args()
    files = [args.folder.resolve() / name for name in ('install-c64.prg', 'loader-c64.prg')]
    expected = ['888b3e5f288b39ee679f3520dd2d792b94dd0ee4977f8b0a2229bbe8bed35885',
                '804608b09d53239ad88620a46b32497e987f1eb263189cce0235e80dd031439c']
    if args.loader == 'bitfire':
        files = [args.folder.resolve() / 'loader/installer']
        expected = ['d5f21a16e5a125f84f138167cecb61db786feb900494b922ff4aa7e659d8648a']
    for path, digest in zip(files, expected):
        if not path.is_file() or hashlib.sha256(path.read_bytes()).hexdigest() != digest:
            parser.error(f'Expected the build documented in README.md at {path}')
    with workspace() as tmp:
        exe = build(tmp, 'fastload', 'tests/fastload.cxx', 'mos6502.cxx', sdl=True)
        if args.programs:
            programs = [p.resolve() for p in args.programs]
        else:
            programs = []
            for size in (46081, 254*24-2, 254*18-1):
                path = tmp / f'{size}.prg'
                path.write_bytes(b'\x01\x08'+bytes((i*17+i//256+size)&255 for i in range(size)))
                programs.append(path)
        for path in programs:
            data = path.read_bytes()
            base = int.from_bytes(data[:2], 'little')
            if len(data) < 3 or not (0x800 <= base < base+len(data)-2 <= 0xd000):
                parser.error(f'{path} must load within $0800-$cfff')
        image = tmp / 'loader.d64'
        if args.loader == 'krill':
            image.write_bytes(blank_disk())
            run(exe, 'make', image, *files, *programs, NTV64_MUTE='1')
            image = image.with_suffix('.saves.d64')
        else:
            writer = args.folder.resolve() / 'd64write' / ('d64write.exe' if os.name == 'nt' else 'd64write')
            cmd = [writer, '-c', image.name, '-h', 'test', '-i', 'bf', '--side', '1']
            for i, path in enumerate(programs):
                copy = tmp / f'{i}.prg'
                copy.write_bytes(path.read_bytes())
                cmd.extend(['-b', copy.name])
            run(*cmd, cwd=tmp)
            files.append('-')  # Bitfire embeds the resident in the installer.
        saved = image.read_bytes()
        raw = image.with_suffix('.g64')
        raw.write_bytes(raw_image(saved))
        for model in ('6569', '6567R8'):
            for disk in (image, raw):
                run(exe, args.loader, disk, *files, *programs, NTV64_MUTE='1', NTV64_1541='1', NTV64_VIC=model)
        assert image.read_bytes() == saved and raw.read_bytes() == raw_image(saved)


if __name__ == '__main__':
    main()
