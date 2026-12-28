"""Build the VIC-II demos away from the user's games and run both hardware tests."""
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
    # x64sc 3.9, NTSC 6567R8, unfiltered 384x200 starting at (0,23).
    # Keep the side borders in the comparison, including open-border pixels.
    ntsc = {
        0x16: (
            0x34fdf214b85f323e, 0x34fdf214b85f323e, 0x34fdf214b85f323e, 0x22471aed043f776f,
            0x22471aed043f776f, 0x22471aed043f776f, 0x22471aed043f776f, 0x22471aed043f776f,
            0x71c36b07e9d91b93, 0x71c36b07e9d91b93, 0x71c36b07e9d91b93, 0x5ade2923b2d4d2d0,
            0x85074ee610f9eade, 0x85074ee610f9eade,
        ),
        0x1b: (
            0xccded5048f551347, 0xccded5048f551347, 0xcb77fcff47783b29, 0x4cc25762f83aad85,
            0x4d23102b8253040d, 0x882fed1339c48281, 0x882fed1339c48281, 0x882fed1339c48281,
        ),
        0x1c: (
            0xbf2f3d6dd55f69c4, 0xbf2f3d6dd55f69c4, 0x00faa02e3d01fe60, 0x2a2eb6c63f6614e4,
            0x781da19aa0db0e1b, 0x4917fdeefe28ba69, 0x4917fdeefe28ba69, 0x4917fdeefe28ba69,
        ),
        0x1d: (
            0x745b638a9dd3f456, 0x745b638a9dd3f456, 0x9889155f034e091b, 0x37d1f9f2c1ba1e8e,
            0x98cb6b2c1e21749f, 0x91c740a28f985a4d, 0x91c740a28f985a4d, 0x91c740a28f985a4d,
        ),
        0x27: (
            0xd493e035d56e5f1e, 0xd493e035d56e5f1e, 0xd493e035d56e5f1e, 0x1feb7e19c7c985c4,
            0x5a8a7b83413e9790, 0x5f0e2c4971c310a6, 0x5f0e2c4971c310a6, 0x5f0e2c4971c310a6,
        ),
    }
    multiplex = (
        0xc170e8064fe4632b, 0xbf00442bbf536b38, 0x383be3c8cdfcd0fe,
        0x78c454f32ddf166b, 0xe199771cf95e9f01, 0xe940f200529351cc,
        0x72ffe2e3ea6b4f45, 0x6d709f9e7b0af51c, 0xb626ce4b4091a455,
    )
    with (games / 'ntsc.txt').open('w') as manifest:
        def probe(name, change, expected, **kwargs):
            build(name, change=change, ntsc=True, **kwargs)
            print(f'games/{name}.prg {expected:x}', file=manifest)

        for reg, hashes in ntsc.items():
            clocks = (14,15,16,17,18,19,25,36,53,54,55,56,57,58) if reg == 0x16 else range(27,35)
            for clock, expected in zip(clocks, hashes):
                probe(f'ntsc{reg}_{clock}', (reg, clock), expected)
        # Write on clocks 53..58 of the Y match line. The two
        # registers have distinct results at the clock-56 boundary.
        early = 0xcea186e1300596b8
        for reg, boundary, late in ((0x15, 0xbeddc021ece7920e, 0x7e9679f20e4415b5),
                                    (0x17, 0x87d0e2915f7d84f8, 0x87d0e2915f7d84f8)):
            for clock, expected in enumerate((early, early, early, boundary, late, late), 53):
                probe(f'expand{reg}_{clock}', (reg, clock), expected)
        for x, expected in enumerate(multiplex, 1):
            probe(f'mux{x}', (0x1c, 30), expected, mux=x*24)
        for color, expected in ((3, 0x048cb1df1ac63d70), (7, 0xdd145f5278e8da58),
                                (14, 0x3c1d4420c02518b8)):
            probe(f'ntscColor{color}', (0x16, 56), expected, edge_color=color)

        # RSEL changes near the left edge and across the line boundary.
        clocks = (14,15,16,17,18,19,60,61,62,63,64,65,66,67)
        borders = {
            (51,0x33): [0x7e9679f20e4415b5]*14,
            (51,0x3b): [0x44e31c36c9b25e25]*6 + [0x42bf398e8530fa9d]*8,
            (247,0x33): [0x44e31c36c9b25e25]*14,
            (247,0x3b): [0x42bf398e8530fa9d]*3 + [0x1b2f862acf33700d]*8 + [0x7e9679f20e4415b5]*3,
        }
        for (y, initial), hashes in borders.items():
            for clock, expected in zip(clocks, hashes):
                probe(f'rows{y}_{initial}_{clock}', None, expected,
                      vertical=(y,initial), clock=clock)

        # Cancel Y expansion on five successive lines, including
        # the clock-15 sprite crunch and the next DMA request.
        clocks = (11,12,13,14,15,16,17,18,19,53,54,55,56,57,58)
        for row, hashes in enumerate((
            [0x6717ae0eae84aae7]*4 + [0x29bf7a96084b51b4]*1 + [0xcea186e1300596b8]*4 + [0x26831fa993249c76]*6,
            [0x26831fa993249c76]*9 + [0x855ae86307eca2e6]*6,
            [0x855ae86307eca2e6]*4 + [0x4d4e19fff1d67086]*1 + [0xcea186e1300596b8]*4 + [0x563d2591fb7b85e]*6,
            [0x563d2591fb7b85e]*9 + [0x6876e2f07bb7a211]*6,
            [0x6876e2f07bb7a211]*4 + [0x6e298c11c04c4da4]*1 + [0xcea186e1300596b8]*4 + [0x340a9ad578e7652e]*6,
        )):
            for clock, expected in zip(clocks, hashes):
                probe(f'cancel{row}_{clock}', (0x17,clock), expected, cancel_y=row)

        # Pulse CSEL near the right edge. The second STA follows a
        # JMP, a variable delay and LDA. Sprite DMA can stall the CPU.
        for clock, hashes in enumerate((
            (0xaad02e80ed501295, 0xaad02e80ed501295, 0x19e4cc65db20f054, 0x22471aed043f776f),
            (0xaad02e80ed501295, 0xaad02e80ed501295, 0x22471aed043f776f, 0x22471aed043f776f),
            (0x95c3ebad45109064, 0x95c3ebad45109064, 0x95c3ebad45109064, 0x95c3ebad45109064),
            (0x5ced470d5e39a824, 0x5ced470d5e39a824, 0xdbf162e2f6d19262, 0xdbf162e2f6d19262),
            (0x5ced470d5e39a824, 0x2091f5fd847c9811, 0xdbf162e2f6d19262, 0xdbf162e2f6d19262),
        ), 54):
            for wait, expected in zip((4,8,12,16), hashes):
                probe(f'csel{clock}_{wait}', (0x16, clock), expected, restore_delay=wait)

        # Change either shared sprite color while both sprites are multicolor.
        for reg, hashes in enumerate((
            (0xd050dcfaf32bc67d, 0xd050dcfaf32bc67d, 0xd050dcfaf32bc67d, 0xd050dcfaf32bc67d,
             0x6808323c793c8c0, 0x1ea72e662ee95d26, 0x6636634eef287ed3, 0x6636634eef287ed3,
             0x6636634eef287ed3, 0x6636634eef287ed3),
            (0xfec6643f90ff5fb, 0xfec6643f90ff5fb, 0xfec6643f90ff5fb, 0xfec6643f90ff5fb,
             0xfec6643f90ff5fb, 0xaa7929ed4cb51717, 0x8a0214679fbc19f0, 0xa2676ee3d27dbcff,
             0xa2676ee3d27dbcff, 0xa2676ee3d27dbcff),
        ), 0x25):
            for clock, expected in enumerate(hashes, 26):
                probe(f'shared{reg}_{clock}', (reg, clock), expected)

        # Sweep all eight dot phases of a clock-30 write.
        for reg, hashes in zip((0x1b,0x1c,0x1d,0x27), (
            (0xe4ba4b3ba984e1af, 0x71cf33adb429185b, 0x9dbdbf538e557886, 0x4cc25762f83aad85,
             0x720ccd21ff9cca9e, 0x9cce904cc96fd36e, 0x8cc1d932886c83a8, 0x6ef6373074e353a7),
            (0xe4cf5bd1b93d9cdd, 0xc7cd690e9b0abcc4, 0x2b4ea095966669e5, 0x2a2eb6c63f6614e4,
             0x848d7259ac4ad152, 0xef82efbb812f5a96, 0x4afb0ebbddbdfa45, 0xdd090f22a0399926),
            (0xb6f4550951ab3fa6, 0xbae40d72f7c9ff0b, 0x2d102e1eab3380a2, 0x37d1f9f2c1ba1e8e,
             0x9bef90d9253faaab, 0x5264e6799954c70, 0xe0c28b6847a11b69, 0xf4766a3f1068a8b7),
            (0xb16a2c5e14b2aa78, 0x455d9f8bbcb908ab, 0xcdb9d7ba80c1be14, 0x1feb7e19c7c985c4,
             0xe1087b8922b26c43, 0x6ea779238136f93f, 0x69d9625e3d638c87, 0xcdd258bb93e9b164),
        )):
            for x, expected in enumerate(hashes, 117):
                probe(f'dot{reg}_{x}', (reg, 30), expected, sprite_x=x)

        # Move sprite 0 across the beam in either direction, just before
        # and after the X comparator reaches 120 and 128.
        for x, hashes in zip((119,120,127,128), (
            (0xf53625def90f77, 0xf53625def90f77, 0xf53625def90f77, 0x7cf3c18532145dc3,
             0x7cf3c18532145dc3, 0x7cf3c18532145dc3),
            (0x7bcf7d76130d369, 0xbba16a861279878a, 0xbba16a861279878a, 0x16f026d511db5263,
             0xa824c71781800d45, 0xa824c71781800d45),
            (0xd88107da35d29b1, 0xd39ce01cb362bd85, 0xd39ce01cb362bd85, 0xb1f5979055aa918d,
             0xcbd9399767592230, 0xcbd9399767592230),
            (0xb5d550e52eb4b2a8, 0xb5d550e52eb4b2a8, 0x976abd18c0df95d8, 0xa90026bcb6b0c400,
             0xa90026bcb6b0c400, 0xf27a6c66d8ab95aa),
        )):
            for start, end, values in ((x,144,hashes[:3]), (144,x,hashes[3:])):
                for clock, expected in enumerate(values, 28):
                    probe(f'move{start}_{end}_{clock}', (0, clock), expected,
                          sprite_x=start, move_x=end)

        # Write YSCROLL with DEC and INC during matrix fetches and the
        # transition to sprite DMA. Clocks are before sprite stalls.
        times = (11,12,13,14,15,16,23,50,53,54,55,56,57,58,59,63,64,65)
        dec = {
            0: (
                0x7e9679f20e4415b5, 0xd1aa9207b720c15d, 0xaeaf652a2f9d9b4d,
                0xaaead48c1582dce5, 0x691b3f9ef1d14efd, 0xca80049a0e52cc75,
                0xf38a4c500ef6beb5, 0x73a45b9d1128ad23, 0x491578c4abb3957b,
                0x93fcb2e94f3284c1, 0x93fcb2e94f3284c1, 0x93fcb2e94f3284c1,
                0x93fcb2e94f3284c1, 0xe0228ab3f06dd369, 0xe0228ab3f06dd369,
                0xe0228ab3f06dd369, 0xe0228ab3f06dd369, 0x718e85ab564c6aa5,
            ),
            1: (
                0xca80049a0e52cc75, 0x5665d3616bee08c1, 0xe917bdf811539e63,
                0x24e10c6a8f42acd9, 0xa4d9cacdd006999d, 0x7445e6b2cde03bf3,
                0x9a05e1ecac646697, 0x93fcb2e94f3284c1, 0xe0228ab3f06dd369,
                0xe0228ab3f06dd369, 0x718e85ab564c6aa5, 0xe0228ab3f06dd369,
                0xe0228ab3f06dd369, 0xe0228ab3f06dd369, 0xe0228ab3f06dd369,
                0xe0228ab3f06dd369, 0xe0228ab3f06dd369, 0xe0228ab3f06dd369,
            ),
            8: (
                0xca80049a0e52cc75, 0x5665d3616bee08c1, 0xe917bdf811539e63,
                0x24e10c6a8f42acd9, 0xa4d9cacdd006999d, 0x7445e6b2cde03bf3,
                0x9a05e1ecac646697, 0x93fcb2e94f3284c1, 0xe0228ab3f06dd369,
                0xe0228ab3f06dd369, 0xe0228ab3f06dd369, 0xe0228ab3f06dd369,
                0xe0228ab3f06dd369, 0xe0228ab3f06dd369, 0xe0228ab3f06dd369,
                0xe0228ab3f06dd369, 0xe0228ab3f06dd369, 0xe0228ab3f06dd369,
            ),
            255: (
                0xdcc73724367ccc4d, 0x2b15f31920907165, 0x7721dbb95b8b449d,
                0x7ec1bf670db4aeb9, 0x4e9963e69d2591a3, 0xb0794aeef8e27611,
                0xd0a0976bf4745477, 0xd014b52170551761, 0xd014b52170551761,
                0xd014b52170551761, 0xd014b52170551761, 0xd014b52170551761,
                0xd014b52170551761, 0xd014b52170551761, 0xd014b52170551761,
                0xd014b52170551761, 0xd014b52170551761, 0xd014b52170551761,
            ),
        }
        dec[128] = dec[8]
        for mask, hashes in dec.items():
            assert len(hashes) == len(times)
            for clock, expected in zip(times, hashes):
                for op, reference in ((0xce, expected), (0xee, 0xb9d1d6a295fd0da1)):
                    name = f'ntscRmw{mask}_{op}_{clock}'
                    build(name, clock-14, op, mask, ntsc=True)
                    print(f'games/{name}.prg {reference:x}', file=manifest)
        modes = {
            0x1b: (
                0xa4a29e77ee0b05d5, 0xa4a29e77ee0b05d5, 0x7006b8372729d03b,
                0x61a4c35d9758eb4f, 0xa7b6ceefa26adf16, 0x8de68bc4ced49d48,
                0x9bfaf54d5bba1d29, 0xc7239339bba706a1, 0xc7239339bba706a1,
            ),
            0x5b: (
                0xd30838bff84ee6fd, 0xd30838bff84ee6fd, 0x7800cdc8716e2c4f,
                0xe3ac4ad9dd3eab1f, 0xa659762f8f97928e, 0xd8acccb35a9b67e4,
                0x26da5db851cb74e9, 0xb09e2ff269976e35, 0xb09e2ff269976e35,
            ),
            0x7b: (
                0xb18110a0fd0172b5, 0xb18110a0fd0172b5, 0x7d054bcbd3bf9d62,
                0x12f91ce08fb00fc0, 0x27d57d08ad7f6cd1, 0x79f3547fe20ac979,
                0x3cf5c527ec5fe4ea, 0x0408c694c3cece11, 0x0408c694c3cece11,
            ),
        }
        for mode, hashes in modes.items():
            for clock, expected in zip((14,16,17,32,54,55,56,57,58), hashes):
                name = f'ntscMode{mode}_{clock}'
                build(name, mode=mode, clock=clock, ntsc=True)
                print(f'games/{name}.prg {expected:x}', file=manifest)
        # Zero selects the full-screen FLI program.
        for lines, expected in (
            (0, 0x669cd598ab1ddf1b),
            (1, 0xfc2b93097bab5a61),
            (2, 0x40d0968bd878ba01),
            (7, 0x21dc7fec9e320aa5),
            (8, 0xbb4cd3d0071f6aa5),
            (17, 0xf1096400a4fe5dc1),
            (32, 0xd518cfbca46e9c75),
        ):
            name = f'ntscFld{lines}'
            build(name, fld=lines, ntsc=True)
            print(f'games/{name}.prg {expected:x}', file=manifest)
    for name in ('raster', 'cartridge'):
        device(name, 'mos6502.cxx', sdl=True, cwd=tmp)
