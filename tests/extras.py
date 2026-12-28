"""Exercise pinned games and any locally supplied PRGs, disks and cartridges."""
import argparse
import os
import shutil

from support import add_jobs, workers, build, root, run, script, workspace

games = root / 'games/extras'
standard = """
mm pong wolf rays-pills hangman-xl-packed defuse64 ghosthour dreadcastle-1.2
cryptmorrow-1.0.1 parking laserinvaders hammurabi TinyBubbles hearts c64maze
c64circuits tenlander balloonflight ronino panik_boom snek64 crowboy nature rex
"""
optional = """
cubism-logo cubism-sine caruso-sine caruso-many caruso-split ballnchain beltrunner
corescape goftancient metalmayhem minotrace overload plekthora portalbuster shalldom
bcjoywadx lightcycle kosmodrom bricks konia pogobot1.2 sfirehawk64
"""


def disk(exe, name, drive=False):
    source = games / (name + '.d64')
    with workspace() as tmp:
        copy = tmp / source.name
        shutil.copyfile(source, copy)
        play(exe, name, tmp, drive=drive)
        if drive and name in ('blackjack', 'briscola', 'motron', 'unigames',
                              'raid', 'roguebot', 'termwalker'):
            from drive import raw_image
            copy.with_suffix('.g64').write_bytes(raw_image(copy.read_bytes()))
            play(exe, name, tmp, drive=True)
        if name == 'mineshaftgap':
            play(exe, name, tmp, drive=True, restore=True)
        if source.read_bytes() != copy.read_bytes():
            raise RuntimeError(f'{name} modified the original disk image')


def play(exe, name, *args, drive=False, restore=False):
    print('Running', name + (' with 1541' if drive else ''), flush=True)
    run(exe, name, *args, NTV64_MUTE='1', NTV64_1541=str(int(drive)),
        SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
        **({'NTV64_TEST_RESTORE': '1'} if restore else {}))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    add_jobs(parser)
    args = parser.parse_args()
    os.environ.pop('NTV64_TEST_RESTORE', None)
    os.environ['NTV64_VIC'] = '6569'
    script('build-roms.py')
    script('games/get-extras.py')
    with workspace() as tmp:
        exe = build(tmp, 'extras', 'tests/extras.cxx', 'mos6502.cxx',
                    defines=('MONITOR',), sdl=True)
        with workers(args.jobs) as submit:
            for name in standard.split():
                submit(play, exe, name)
            for name in ('blackjack', 'briscola', 'unigames', 'motron', 'gladsheim', 'raid'):
                submit(disk, exe, name)
            for name in optional.split():
                if (games / (name + '.prg')).is_file():
                    submit(play, exe, name)
            for name in ('blackjack', 'briscola', 'unigames', 'motron', 'raid', 'mineshaftgap',
                         'termwalker', 'soilediron', 'brokenaltars', 'comchinko', 'roguebot',
                         'trenchangle'):
                if (games / (name + '.d64')).is_file():
                    submit(disk, exe, name, drive=True)
            for name in ('stercore_xd', 'death_weapon', 'dead_test'):
                if (games / (name + '.crt')).is_file():
                    submit(play, exe, name)

        print('NTSC gameplay checks', flush=True)
        os.environ['NTV64_VIC'] = '6567R8'
        with workers(args.jobs) as submit:
            for name in ('pong', 'hammurabi', 'ghosthour', 'hangman-xl-packed',
                         'TinyBubbles', 'panik_boom'):
                submit(play, exe, name)
            for name in ('sfirehawk64.prg', 'stercore_xd.crt', 'death_weapon.crt', 'dead_test.crt'):
                if (games / name).is_file():
                    submit(play, exe, (games / name).stem)


if __name__ == '__main__':
    main()
