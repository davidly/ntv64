"""Build the PAL demos away from the user's games and run both hardware tests."""
import shutil

from support import device, root, script, workspace

script('build-roms.py')
with workspace() as tmp:
    games = tmp / 'games'
    games.mkdir()
    for demo in ('lightpen', 'raster', 'borders', 'crunch', 'ecm', 'dma'):
        generator = games / (demo + '.py')
        shutil.copyfile(root / 'games' / generator.name, generator)
        script(generator, cwd=tmp)
    for name in ('raster', 'cartridge'):
        device(name, 'mos6502.cxx', sdl=True, cwd=tmp)
