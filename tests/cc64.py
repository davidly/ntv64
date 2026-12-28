"""Compile four programs inside ntv64 with a local cc64 checkout."""
import argparse
import decimal
import os
from pathlib import Path
import re
import shlex
import shutil
import subprocess
import tempfile

from drive import blank_disk

root = Path(__file__).resolve().parents[1]


def build(tmp, source='native.cxx', defines=(), extra_flags=()):
    sources = [root/'tests'/source, root/'mos6502.cxx']
    if os.name == 'nt':
        sdl = Path(os.environ['SDL2_DIR'])
        subprocess.run(['cl', '/nologo', '/std:c++17', '/O2', '/EHsc', '/DNOMINMAX',
                        '/I'+str(root), '/I'+str(sdl/'include'),
                        *('/D'+d for d in defines), *sources,
                        '/Fe:guest.exe', sdl/'lib/x64/SDL2.lib'], cwd=tmp, check=True)
        return tmp/'guest.exe'
    flags = shlex.split(subprocess.check_output(
        ['pkg-config', '--cflags', '--libs', 'sdl2'], text=True))
    subprocess.run([os.environ.get('CXX', 'c++'), '-std=c++17', '-O3', '-I', root,
                    *('-D'+d for d in defines), *sources, *flags, *extra_flags, '-o', tmp/'guest'], check=True)
    return tmp/'guest'


def run(folder, exe, *args):
    env = dict(os.environ, NTV64_MUTE='1', NTV64_1541=str(int(args[0] in ('compile','forth','turbo'))))
    p = subprocess.run([exe, *args], cwd=folder, env=env, timeout=240,
                       stdin=subprocess.DEVNULL, capture_output=True, text=True)
    cycles = re.search(r'^cycles (\d+)$', p.stderr, re.M)
    if p.returncode or not cycles or 'ERROR' in p.stdout:
        raise RuntimeError(f'{args}\n{p.stdout}\n{p.stderr}')
    return int(cycles[1]), p.stdout


def petscii(source):
    # cc64's custom character set places the braces at $DB and $DD.
    return bytes(13 if c==10 else c-32 if 97<=c<=122 else c+128 if 65<=c<=90
                 else c+96 if c in (123,125) else c for c in source.encode('ascii'))


def benchmark(tmp, exe, files, name, expected, args):
    folder = tmp/name
    folder.mkdir()
    (folder/'work.d64').write_bytes(blank_disk())
    source = (root/'tests/cc64'/f'{name}.c').read_text(encoding='ascii')
    (folder/'source.seq').write_bytes(petscii(source))
    build_cycles, _ = run(folder, exe, 'compile', files, name.upper())
    # Boot a new machine so the test can only pass with persisted code.
    cycles, output = run(folder, exe, 'work.saves.d64', name.upper())
    if '\n'+expected+'\n' not in output or not output.endswith('READY.\n'):
        raise RuntimeError(output)
    if args.output:
        with (args.output/f'{name}.d64').open('xb') as target:
            with (folder/'work.saves.d64').open('rb') as disk:
                shutil.copyfileobj(disk, target)
    print(f'{name}: compile ~{build_cycles:,}, run {cycles:,} cycles', flush=True)
    if args.basic and name!='hello':
        basic, output = run(folder, exe, root/f'{name}.bas')
        if name=='ttt':
            valid = output.count(': DRAW')==3 and 'FINAL MOVE COUNT: 6493' in output
        else:
            valid = expected in output
        if not valid or not output.endswith('READY.\n'):
            raise RuntimeError(output)
        print(f'  BASIC {basic:,} cycles, C speedup {basic/cycles:.2f}x', flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('checkout', type=Path, help='path to pzembrod/cc64')
    parser.add_argument('--basic', action='store_true', help='also time the BASIC listings')
    parser.add_argument('--output', type=Path, help='keep local D64s in a new directory')
    args = parser.parse_args()
    files = args.checkout.resolve()/'c64files'
    if not (files/'cc64').is_file():
        parser.error(f'missing {files/"cc64"}')
    if args.output:
        args.output.mkdir()
    decimal.getcontext().prec = 205
    digits = str(decimal.Decimal(1).exp())[:193]
    with tempfile.TemporaryDirectory() as work:
        tmp = Path(work).resolve()
        exe = build(tmp)
        for name, expected in [('hello','HELLO, WORLD!'), ('sieve','1899'),
                               ('e',digits), ('ttt','555\n6493')]:
            benchmark(tmp, exe, files, name, expected, args)


if __name__ == '__main__':
    main()
