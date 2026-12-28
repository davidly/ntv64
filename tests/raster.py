"""Build the PAL demos away from the user's games and run both hardware tests."""
import runpy
import shutil

from support import device, root, script, workspace

# PAL x64sc 3.9, 6569R3. FNV-1a over the active palette indices.
# Keys select the sprite enable mask and the opcode writing $D011.
clocks = (10, 11, 12, 13, 14, 15, 16, 24, 50, 51, 52, 53, 54, 55)
captures = {
    (0, 0xce): (
        0x450b20349f73bdb5, 0x450b20349f73bdb5, 0x2fe1e4531a29895d, 0x1ac4a230192b9b4d,
        0x2850e1618b213ce5, 0x46c3646728f326fd, 0x9b321f0b1005d875, 0xe2d0ab6b304e148b,
        0xfb6ac61aaf6bdc23, 0x39e73ec0e113d4a9, 0x2eaca924528186a5, 0x847d12dd077e47b,
        0x84028fa140051ac1, 0x84028fa140051ac1),
    (0, 0xee): (
        0xb2f17c9e821c85b3, 0x3230b56501a42fa1, 0x3230b56501a42fa1, 0x3230b56501a42fa1,
        0x3230b56501a42fa1, 0x3230b56501a42fa1, 0x3230b56501a42fa1, 0x3230b56501a42fa1,
        0x3230b56501a42fa1, 0x3230b56501a42fa1, 0x3230b56501a42fa1, 0x3230b56501a42fa1,
        0x3230b56501a42fa1, 0x3230b56501a42fa1),
    (1, 0xce): (
        0x46c3646728f326fd, 0x9b321f0b1005d875, 0x1c17e911f7c9fac1, 0x1fcaf75b5ea7cd63,
        0x2c16aa437d521ed9, 0x18ce49834305919d, 0x22c5d60308f612f3, 0xa04ce8228cdd957b,
        0x84028fa140051ac1, 0x84028fa140051ac1, 0x902652a628905169, 0xb59a47ea3f5a22a5,
        0x902652a628905169, 0x902652a628905169),
    (1, 0xee): (
        0xb2f17c9e821c85b3, 0x3230b56501a42fa1, 0x3230b56501a42fa1, 0x3230b56501a42fa1,
        0x3230b56501a42fa1, 0x3230b56501a42fa1, 0x3230b56501a42fa1, 0x3230b56501a42fa1,
        0x3230b56501a42fa1, 0x3230b56501a42fa1, 0x3230b56501a42fa1, 0x3230b56501a42fa1,
        0x3230b56501a42fa1, 0x3230b56501a42fa1),
    (129, 0xce): (
        0x18ce49834305919d, 0x22c5d60308f612f3, 0x350d1cc7b59885d1, 0x5689f22125ce62b5,
        0xe2d0ab6b304e148b, 0x4d88c078cd95f76f, 0xa3fdc1bc20732cd7, 0xae3b9238f5cdc0a3,
        0x902652a628905169, 0x902652a628905169, 0x902652a628905169, 0x902652a628905169,
        0x902652a628905169, 0x902652a628905169),
    (129, 0xee): (
        0xb2f17c9e821c85b3, 0x3230b56501a42fa1, 0x3230b56501a42fa1, 0x3230b56501a42fa1,
        0x3230b56501a42fa1, 0x3230b56501a42fa1, 0x3230b56501a42fa1, 0x3230b56501a42fa1,
        0x3230b56501a42fa1, 0x3230b56501a42fa1, 0x3230b56501a42fa1, 0x3230b56501a42fa1,
        0x3230b56501a42fa1, 0x3230b56501a42fa1),
    (255, 0xce): (
        0xa04ce8228cdd957b, 0xa00a7feaf5e4e04d, 0xf71aae1ae675dd65, 0xd97ac8733d4c49d,
        0xf8f6bdac420d3cb9, 0xae3b9238f5cdc0a3, 0xa53b6de2ed597411, 0x79c332bf81f60d53,
        0xc99e3daa73b26561, 0xc99e3daa73b26561, 0xc99e3daa73b26561, 0xc99e3daa73b26561,
        0xc99e3daa73b26561, 0xc99e3daa73b26561),
    (255, 0xee): (
        0xb2f17c9e821c85b3, 0x3230b56501a42fa1, 0x3230b56501a42fa1, 0x3230b56501a42fa1,
        0x3230b56501a42fa1, 0x3230b56501a42fa1, 0x3230b56501a42fa1, 0x3230b56501a42fa1,
        0x3230b56501a42fa1, 0x3230b56501a42fa1, 0x3230b56501a42fa1, 0x3230b56501a42fa1,
        0x3230b56501a42fa1, 0x3230b56501a42fa1),
}


script('build-roms.py')
with workspace() as tmp:
    games = tmp / 'games'
    games.mkdir()
    for demo in ('lightpen', 'raster', 'borders', 'crunch', 'ecm', 'dma'):
        generator = games / (demo + '.py')
        shutil.copyfile(root / 'games' / generator.name, generator)
        script(generator, cwd=tmp)
    build = runpy.run_path(str(games / 'dma.py'))['build']
    with (games / 'rmw.txt').open('w') as manifest:
        for (mask, opcode), hashes in captures.items():
            assert len(hashes) == len(clocks)
            for clock, expected in zip(clocks, hashes):
                name = f'rmw{mask}_{opcode}_{clock}'
                build(name, clock-14, opcode, mask)
                print(f'games/{name}.prg {expected:x}', file=manifest)
    for name in ('raster', 'cartridge'):
        device(name, 'mos6502.cxx', sdl=True, cwd=tmp)
