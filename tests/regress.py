"""Build ntv64 and run its portable regression suites."""
import argparse
import os
from pathlib import Path

from support import device, frontends, root, run, script, windows


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--ci', action='store_true', help='only isolated firmware-free checks')
    parser.add_argument('--games', action='store_true', help='include game tests and downloads')
    parser.add_argument('--opcodes', action='store_true', help='include 2,440,000 CPU vectors')
    parser.add_argument('--cache', type=Path, help='CPU vector cache directory (implies --opcodes)')
    parser.add_argument('--all', action='store_true', help='CI, ROMs, games and CPU vectors')
    args = parser.parse_args()
    if args.ci and (args.games or args.opcodes or args.cache or args.all):
        parser.error('--ci runs alone and never uses local firmware')

    if args.ci or args.all:
        script('tests/ci.py', timeout=900)
        if args.ci:
            return

    os.environ.update(SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy')
    os.environ.pop('NTV64_MUTE', None)
    frontends()
    script('tests/smoke.py')
    run(root / ('monitor/monitor.exe' if windows else 'monitor/monitor'), '--smoke')
    for name in ('raster', 'timers', 'banking', 'drive', 'keyboard'):
        script(f'tests/{name}.py')
    device('via')
    device('sid')
    script('test-sound.py')

    if args.games or args.all:
        for game in ('games.d64', 'bitmap.prg', 'scroll.prg', 'space-shooter.prg',
                     'space-shooter-15.prg', 'rocketlnd.prg', 'snake64.prg', 't2048.prg'):
            if not (root / 'games' / game).is_file():
                parser.error(f'Missing games/{game} (see README.md)')
        for name in ('extras', 'disk', 'bitmap', 'scroll', 'shooter', 'rocket',
                     'snake', 't2048', 'queen'):
            print('Running', name, flush=True)
            script(f'tests/{name}.py', timeout=None)

    if args.opcodes or args.cache or args.all:
        cache = [args.cache.resolve()] if args.cache else []
        script('tests/opcodes.py', *cache, timeout=None)
    print('Regression suite passed')


if __name__ == '__main__':
    main()
