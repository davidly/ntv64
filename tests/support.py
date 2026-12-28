"""Shared build and process helpers for the ntv64 tests."""
from contextlib import contextmanager
import os
from pathlib import Path
import shlex
import shutil
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[1]
windows = os.name == 'nt'


def run(*args, cwd=root, timeout=240, **env):
    subprocess.run(args, cwd=cwd, env=dict(os.environ, **env), check=True, timeout=timeout)


def script(path, *args, **options):
    run(sys.executable, root / path, *args, **options)


def frontends(tree=root):
    # Exercise the same release builds used outside the test suite.
    if windows:
        run('cmd', '/d', '/c', 'm.bat', cwd=tree)
    else:
        run('bash', 'm.sh', cwd=tree)
        run('bash', 'monitor/m.sh', cwd=tree)


def build(tmp, name, *sources, defines=(), sdl=False, tree=root, flags=()):
    """Keep compiler outputs and the Windows runtime beside the test executable."""
    exe = tmp / (name + '.exe' if windows else name)
    files = [tree / src for src in sources]
    if windows:
        if os.environ.get('VSCMD_ARG_TGT_ARCH') != 'x64':
            sys.exit('Use the Visual Studio x64 developer prompt.')
        args = ['cl', '/nologo', '/std:c++17', '/O2', '/EHsc', '/DNOMINMAX',
                '/I' + str(tree), '/Fe:' + str(exe), *('/D' + d for d in defines)]
        libs = []
        if sdl:
            sdk = Path(os.environ.get('SDL2_DIR', '')).resolve()
            if not (sdk / 'include/SDL.h').is_file():
                sys.exit('Set SDL2_DIR to the SDL2 VC development directory.')
            args.append('/I' + str(sdk / 'include'))
            libs.append(sdk / 'lib/x64/SDL2.lib')
            shutil.copyfile(sdk / 'lib/x64/SDL2.dll', tmp / 'SDL2.dll')
        run(*args, *flags, *files, *libs, cwd=tmp)
    else:
        libs = []
        if sdl:
            libs = shlex.split(subprocess.check_output(
                ['pkg-config', '--cflags', '--libs', 'sdl2'], text=True))
        run(os.environ.get('CXX', 'c++'), '-std=c++17', '-O3', '-I', tree,
            *('-D' + d for d in defines), *flags, *files, *libs, '-o', exe, cwd=tmp)
    return exe


@contextmanager
def workspace():
    with tempfile.TemporaryDirectory() as tmp:
        yield Path(tmp)


def device(name, *extra, defines=(), sdl=False, tree=root, cwd=None):
    source = 'ntv64.cxx' if name == 'keyboard' else f'tests/{name}.cxx'
    with workspace() as tmp:
        exe = build(tmp, name, source, *extra, defines=defines, sdl=sdl, tree=tree)
        run(exe, cwd=cwd or tree, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy')


@contextmanager
def monitor(*tests):
    script('build-roms.py')
    with workspace() as tmp:
        defines = ['NDEBUG', 'MONITOR', *('TEST_' + test for test in tests)]
        exe = build(tmp, 'monitor', 'ntv64.cxx', 'mos6502.cxx', defines=defines, sdl=True)

        def launch(*args, **env):
            run(exe, *args, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', **env)

        yield launch
