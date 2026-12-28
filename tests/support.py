"""Shared build and process helpers for the ntv64 tests."""
from concurrent.futures import ThreadPoolExecutor, as_completed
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


def default_jobs():
    cores = getattr(os, 'process_cpu_count', os.cpu_count)() or 1
    # Reserve roughly a GiB per compiler. Small boards should run serially.
    limit = 4
    if windows:
        import ctypes
        # MEMORYSTATUSEX begins with two DWORDs followed by seven DWORDLONGs.
        info = (ctypes.c_ulonglong * 8)()
        info[0] = ctypes.sizeof(info)
        if ctypes.windll.kernel32.GlobalMemoryStatusEx(ctypes.byref(info)):
            limit = info[1] >> 30
    else:
        try:
            limit = os.sysconf('SC_PHYS_PAGES') * os.sysconf('SC_PAGE_SIZE') >> 30
        except (ValueError, OSError):
            pass
    return max(1, min(cores, limit, 16))


def add_jobs(parser):
    def positive(value):
        count = int(value)
        if count < 1:
            raise ValueError('jobs must be positive')
        return count
    parser.add_argument('-j', '--jobs', type=positive, default=default_jobs(),
                        help='maximum concurrent jobs (default %(default)s, 1 for serial)')


@contextmanager
def workers(jobs):
    """Run subprocess jobs inline in serial mode. Join before removing fixtures."""
    if jobs == 1:
        def inline(fn, *args, **kwargs):
            fn(*args, **kwargs)
        yield inline
        return
    with ThreadPoolExecutor(max_workers=jobs) as pool:
        tasks = []

        def submit(fn, *args, **kwargs):
            tasks.append(pool.submit(fn, *args, **kwargs))

        try:
            yield submit
            for task in as_completed(tasks):
                task.result()
        finally:
            for task in tasks:
                task.cancel()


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
                '/I' + str(tree), *('/D' + d for d in defines)]
        libs = []
        if sdl:
            sdk = Path(os.environ.get('SDL2_DIR', '')).resolve()
            if not (sdk / 'include/SDL.h').is_file():
                sys.exit('Set SDL2_DIR to the SDL2 VC development directory.')
            args.append('/I' + str(sdk / 'include'))
            libs.append(sdk / 'lib/x64/SDL2.lib')
            shutil.copyfile(sdk / 'lib/x64/SDL2.dll', tmp / 'SDL2.dll')
        args += list(flags)
        target = ['/Fe:' + str(exe)]
    else:
        args = [os.environ.get('CXX', 'c++'), '-std=c++17', '-O3', '-I', tree,
                *('-D' + d for d in defines), *flags]
        libs = []
        if sdl:
            args.extend(shlex.split(subprocess.check_output(
                ['pkg-config', '--cflags', 'sdl2'], text=True)))
            libs = shlex.split(subprocess.check_output(
                ['pkg-config', '--libs', 'sdl2'], text=True))
        target = ['-o', exe]

    if os.environ.get('NTV64_CCACHE') == '1':
        # Cache single translation units only. Keep firmware-bearing objects
        # local and link a fresh executable in the private test workspace.
        objects = []
        for index, source in enumerate(files):
            obj = tmp / (f'{index}.obj' if windows else f'{index}.o')
            output = ['/c', '/Fo' + str(obj)] if windows else ['-c', '-o', obj]
            # djl_os.hxx includes the build time. Use reproducible metadata
            # for test objects without changing the release build or clock.
            run('ccache', *args, *output, source, cwd=tmp, CCACHE_REMOTE_STORAGE='',
                SOURCE_DATE_EPOCH=os.environ.get('SOURCE_DATE_EPOCH', '0'))
            objects.append(obj)
        files = objects
    run(*args, *files, *target, *libs, cwd=tmp)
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
