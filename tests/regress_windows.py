"""Run the local ROM suite from a VS 2022 x64 developer prompt."""
import os
from pathlib import Path
import shutil
import sys
import tempfile

import ci


def main():
    if not ci.windows or os.environ.get('VSCMD_ARG_TGT_ARCH') != 'x64':
        sys.exit('Use a Windows x64 Visual Studio developer prompt with SDL2_DIR set.')
    os.chdir(ci.root)
    os.environ.update(SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy')
    os.environ.pop('NTV64_MUTE', None)
    ci.run('cmd', '/c', 'm.bat')
    ci.run('cmd', '/c', 'smoke.bat')
    for script in ('tests/timers.py', 'tests/banking.py', 'tests/drive.py', 'test-sound.py'):
        ci.run(sys.executable, script)

    # Unlike CI these tests use the checked local firmware. Keep the test
    # executables private and generate the demo PRGs away from local games.
    with tempfile.TemporaryDirectory() as tmp:
        os.chdir(tmp)
        try:
            ci.copy_sources()
            for name in ('roms.hxx', 'SDL2.dll', 'keyboard.bas'):
                shutil.copyfile(ci.root / name, name)
            Path('games').mkdir()
            for name in ('lightpen', 'raster', 'borders', 'crunch', 'ecm', 'dma'):
                script = Path('games') / (name + '.py')
                shutil.copyfile(ci.root / script, script)
                ci.run(sys.executable, script)
            ci.test('keyboard', 'mos6502.cxx', defines=('MONITOR', 'TEST_KEYBOARD'), sdl=True)
            ci.test('cartridge', 'mos6502.cxx', sdl=True)
            ci.test('raster', 'mos6502.cxx', sdl=True)
        finally:
            os.chdir(ci.root)
    print('Windows ROM regression suite passed')


if __name__ == '__main__':
    main()
