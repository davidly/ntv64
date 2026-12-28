"""Compile both frontends and test devices in an isolated, firmware-free tree."""
import hashlib
import os
from pathlib import Path
import shlex
import shutil
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
windows = os.name == 'nt'


def run(*args):
    subprocess.run(args, check=True, timeout=240)


def test(name, *extra, defines=(), sdl=False):
    source = 'ntv64.cxx' if name == 'keyboard' else f'tests/{name}.cxx'
    sources = [source, *extra]
    macros = ['-D' + name for name in defines]
    if windows:
        flags = ['/I' + os.path.join(os.environ['SDL2_DIR'], 'include')] if sdl else []
        libs = [os.path.join(os.environ['SDL2_DIR'], 'lib', 'x64', 'SDL2.lib')] if sdl else []
        run('cl', '/nologo', '/std:c++17', '/O2', '/EHsc', '/DNOMINMAX', '/I.',
            *macros, *flags, '/Fe:' + name + '.exe', *sources, *libs)
        run('.\\' + name + '.exe')
    else:
        flags = shlex.split(subprocess.check_output(
            ['pkg-config', '--cflags', '--libs', 'sdl2'], text=True)) if sdl else []
        run(os.environ.get('CXX', 'c++'), '-std=c++17', '-O2', '-I.',
            *macros, *sources, *flags, '-o', name)
        run('./' + name)


def copy_sources():
    for pattern in ('*.cxx', '*.hxx', 'm.*', 'build-roms.py', 'monitor/*.hxx',
                    'monitor/m.sh', 'tests/*.hxx', 'tests/*.cxx'):
        for src in root.glob(pattern):
            if src.name == 'roms.hxx':
                continue
            dest = src.relative_to(root)
            dest.parent.mkdir(exist_ok=True)
            shutil.copy2(src, dest)


def check():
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
    if windows:
        run('cmd', '/c', 'm.bat')
        run('.\\ntv64.exe', '--help')
    else:
        run('bash', 'm.sh')
        run('bash', 'monitor/m.sh')
        run('./ntv64', '--help')
    os.environ.update(SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy')
    command = '.\\ntv64.exe' if windows else './ntv64'
    output = subprocess.check_output([command], input='ab42\n', text=True, timeout=10)
    if output != 'AB42\n':
        raise RuntimeError(f'GETIN pipe echo mismatch: {output!r}')
    print('GETIN pipe input passed')
    test('keyboard', 'mos6502.cxx', sdl=True,
         defines=('MONITOR', 'TEST_KEYBOARD', 'NTV64_NO_FIRMWARE'))
    test('cycles', 'mos6502.cxx', defines=('TEST_6502',))
    test('timers')
    test('sid')
    test('sprites')
    test('cartridge', 'mos6502.cxx', defines=('NTV64_NO_FIRMWARE',), sdl=True)
    test('raster', 'mos6502.cxx', defines=('NTV64_NO_FIRMWARE',), sdl=True)


if __name__ == '__main__':
    with tempfile.TemporaryDirectory() as tmp:
        os.chdir(tmp)
        try:
            check()
        finally:
            os.chdir(root)
