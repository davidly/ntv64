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


# Consecutive PAL frames starting at clock 3,500,000, then every 19,656 clocks.
scroll_frames = {
    (14, 206, 0): (
        0x99c018af5536697d, 0x2850e1618b213ce5, 0x5eeac4f495f7a6d5, 0xdda5694f38b1f6bd,
        0x7effc409277c1c69, 0x9ad08924efab1ed9, 0xec32323e65ead611, 0x4fce47cba1a60dd9),
    (15, 238, 1): (
        0xf269a3d2ea65b5e3, 0x3230b56501a42fa1, 0x83e4f0326b068111, 0xad1aafcf0c4ed825,
        0x6d1115a6a0a2fe05, 0xf65c570ce21260ea, 0x674fd798d3d3a7c7, 0x7a21a74019210fa3),
    (16, 206, 129): (
        0xb457b09a4902b12f, 0xa3fdc1bc20732cd7, 0x02258467e1c177af, 0xc62869d13bfa6f27,
        0x753e524ba26bac5f, 0x21761426dbaeb137, 0xc41d9dd5b089cc3f, 0xc406f572491d45d7),
    (53, 238, 255): (
        0xf269a3d2ea65b5e3, 0x3230b56501a42fa1, 0x83e4f0326b068111, 0xad1aafcf0c4ed825,
        0x6d1115a6a0a2fe05, 0xf65c570ce21260ea, 0x674fd798d3d3a7c7, 0x7a21a74019210fa3),
    (10, 206, 1): (
        0x2aeaac450859633d, 0x46c3646728f326fd, 0x75dedeb1b320220d, 0x4f073bdc6c689281,
        0x4a8e12db1815e2cd, 0xaa8f5da73bd031fd, 0xec70811f7ad916cd, 0x1ed0f9d093f0e9f1),
    (17, 238, 129): (
        0xf269a3d2ea65b5e3, 0x3230b56501a42fa1, 0x83e4f0326b068111, 0xad1aafcf0c4ed825,
        0x6d1115a6a0a2fe05, 0xf65c570ce21260ea, 0x674fd798d3d3a7c7, 0x7a21a74019210fa3),
    (51, 206, 255): (
        0x568efc41826148d7, 0xc99e3daa73b26561, 0xf0b2f6317b04a7e9, 0x8fc19868deba1c25,
        0x62fcf74c4cd536d5, 0xcad79fd1cb8423e2, 0xf0a5bd7ba379c743, 0x085855f93924ad8b),
    (55, 238, 0): (
        0xf269a3d2ea65b5e3, 0x3230b56501a42fa1, 0x83e4f0326b068111, 0xad1aafcf0c4ed825,
        0x6d1115a6a0a2fe05, 0xf65c570ce21260ea, 0x674fd798d3d3a7c7, 0x7a21a74019210fa3),
}

# Composite sprite and bitmap palette indices, x64sc 3.9 PAL.
# Sweep CSEL at both borders, other registers across the sprite pair.
sprite_frames = {
    0x16: (
        0xb0b39c76d6d2e4be, 0xb0b39c76d6d2e4be, 0xc9cfb08d1289206f, 0xc9cfb08d1289206f,
        0xda5aabe20f7b6293, 0xda5aabe20f7b6293, 0x79e3222b684515e, 0x79e3222b684515e),
    0x1b: (
        0x3d615b85ac7ad147, 0x3d615b85ac7ad147, 0xee331bc041788e29, 0x175c4405bb27e685,
        0xbfc9358ad1ee310d, 0xd8ba3a26677c3181, 0xd8ba3a26677c3181, 0xd8ba3a26677c3181),
    0x1c: (
        0xa774a51c60290e44, 0xa774a51c60290e44, 0xcc232f6eca0e08e0, 0x78d5324c75fb8964,
        0xb453c42f7da92e1b, 0x7338f2298a3ea569, 0x7338f2298a3ea569, 0x7338f2298a3ea569),
    0x1d: (
        0x99e1e20094cb1d6, 0x99e1e20094cb1d6, 0x4d4a58a64e98951b, 0xb4bec30e9597080e,
        0x994f6b572140a9f, 0x1f8daf653a0af34d, 0x1f8daf653a0af34d, 0x1f8daf653a0af34d),
    0x27: (
        0x12397c622b976d9e, 0x12397c622b976d9e, 0x12397c622b976d9e, 0xfd2f662b202daf44,
        0xfd8917190d0f4710, 0xb07308dc23b70326, 0xb07308dc23b70326, 0xb07308dc23b70326),
}

fld_frames = {
    1: 0x889a7d6625c7d861,
    16: 0xc81d9f9d81164915,
    2: 0x64350c1f14683401,
    3: 0x310624a882da8c0d,
    31: 0x827f46ca25621475,
    48: 0x2f173ed96f315fd5,
    64: 0x85a48e453ba9eb35,
    7: 0xb5539b87b946d2a5,
    8: 0x38beaabeea34a2a5,
    9: 0x1bc9bf0bd9a18431,
}
mode_frames = {
    (0x7b, 21): 0xc50b49bd38739db1,
    (0x7b, 25): 0xcb9527f9a420a24,
    (0x7b, 31): 0xbaa97ed7bb7ed0ba,
    (0x7b, 40): 0x1d7d2da7e57262d2,
    (0x7b, 48): 0x6dda6f32b8a9c3a0,
    (0x1b, 21): 0xfa731189b3d325f8,
    (0x1b, 25): 0xa9ee7a52e2681bd,
    (0x1b, 31): 0x282d4520661e63b7,
    (0x1b, 40): 0x45077b75edc2f989,
    (0x1b, 48): 0x7746b10c6c26a477,
    (0x3f, 21): 0x450b20349f73bdb5,
    (0x3f, 25): 0x450b20349f73bdb5,
    (0x3f, 31): 0x450b20349f73bdb5,
    (0x3f, 40): 0x450b20349f73bdb5,
    (0x3f, 48): 0x450b20349f73bdb5,
    (0x5b, 21): 0x8430e2c17f5faac4,
    (0x5b, 25): 0xb660aa68236e9675,
    (0x5b, 31): 0x8b1724380ce3b997,
    (0x5b, 40): 0x940b89ae2302b1a1,
    (0x5b, 48): 0x5601936e40d0218f,
}

modern_frames = {
    (0x7b, 21): 0x8519dd2c720308b3,
    (0x7b, 25): 0xfe64420b1ded150f,
    (0x7b, 31): 0xeda0e96235feab53,
    (0x7b, 40): 0x68adce4307ce2b91,
    (0x7b, 48): 0x67bf4dc3f24fbd75,
    (0x1b, 21): 0x16770655c7749a79,
    (0x1b, 25): 0x317dbeed96f345cd,
    (0x1b, 31): 0xb7dca88f39099b15,
    (0x1b, 40): 0x847e18876f1836c1,
    (0x1b, 48): 0xcac7d8fab998ab55,
    (0x3f, 21): 0x450b20349f73bdb5,
    (0x3f, 25): 0x450b20349f73bdb5,
    (0x3f, 31): 0x450b20349f73bdb5,
    (0x3f, 40): 0x450b20349f73bdb5,
    (0x3f, 48): 0x450b20349f73bdb5,
    (0x5b, 21): 0x6aff2d1ea50a6185,
    (0x5b, 25): 0x6886cec0f5ef7eb1,
    (0x5b, 31): 0x3a5a02561f3d2175,
    (0x5b, 40): 0xbf2fbd238d3c65d,
    (0x5b, 48): 0x2e20d782586cf10d,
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
        for lines, expected in fld_frames.items():
            name = f'fld{lines}'
            build(name, fld=lines)
            print(f'games/{name}.prg {expected:x}', file=manifest)
        for (mode, clock), expected in mode_frames.items():
            name = f'mode{mode}_{clock}'
            build(name, mode=mode, clock=clock)
            print(f'games/{name}.prg {expected:x}', file=manifest)
        for (mask, opcode), hashes in captures.items():
            assert len(hashes) == len(clocks)
            for clock, expected in zip(clocks, hashes):
                name = f'rmw{mask}_{opcode}_{clock}'
                build(name, clock-14, opcode, mask)
                print(f'games/{name}.prg {expected:x}', file=manifest)
    with (games / 'scroll.txt').open('w') as manifest:
        for (clock, opcode, mask), hashes in scroll_frames.items():
            name = f'scroll{clock}_{opcode}_{mask}'
            build(name, clock-14, opcode, mask, animate=True)
            print(f'games/{name}.prg', *(f'{h:x}' for h in hashes), file=manifest)
    with (games / 'sprites.txt').open('w') as manifest:
        for reg, hashes in sprite_frames.items():
            times = (15,16,17,18,54,55,56,57) if reg == 0x16 else range(27,35)
            for clock, expected in zip(times, hashes):
                name = f'pair{reg}_{clock}'
                build(name, change=(reg, clock))
                print(f'games/{name}.prg {expected:x}', file=manifest)
    with (games / 'modern.txt').open('w') as manifest:
        for (mode, clock), expected in modern_frames.items():
            print(f'games/mode{mode}_{clock}.prg {expected:x}', file=manifest)
    # x64sc 3.9, PAL 6569R3 and 8565. Each pair packs the first
    # and second collision read, with sprite 0 moving from X=110 to 125.
    reads = {
        (30,30): [0x0300]*7 + [0x0303] + [0x0003]*8,
        (30,31): [0x0300]*15 + [0x0303],
        (31,30): [0x0302]*5 + [0x0303]*3 + [0x0103]*6 + [0x0003]*2,
        (31,31): [0x0300]*7 + [0x0302]*6 + [0x0303]*3,
    }
    # The second read is sensitive to latch clear timing. Clearing
    # as early as x64sc fails the independent spritevssprite diagnostic.
    # Track the precise differences, including positions where both agree.
    second = {
        (30,30): [0]*11 + [3]*5,
        (30,31): [0]*16,
        (31,30): [0]*2 + [2]*6 + [3]*8,
        (31,31): [0]*10 + [2]*6,
    }
    with (games / 'collision.txt').open('w') as manifest:
        for (reg, clock), samples in reads.items():
            for x, expected in enumerate(samples, 110):
                name = f'hit{reg}_{clock}_{x}'
                build(name, change=(reg, clock), sprite_x=x)
                observed = second[reg, clock][x-110]
                print(f'games/{name}.prg {expected:x} {observed}', file=manifest)
    with (games / 'edges.txt').open('w') as manifest:
        for start, expected in ((14, 0x34fdf214b85f323e), (17, 0x22471aed043f776f),
                                (53, 0x71c36b07e9d91b93), (56, 0x85074ee610f9eade)):
            for clock in range(start, start+3):
                name = f'edge{clock}'
                build(name, change=(0x16, clock))
                print(f'games/{name}.prg {expected:x}', file=manifest)
    for clock in (14, 25, 36, 54):
        build(f'ntsc{clock}', change=(0x16, clock), ntsc=True)
    for name in ('raster', 'cartridge'):
        device(name, 'mos6502.cxx', sdl=True, cwd=tmp)
