"""Build ntv64 and run its portable regression suites."""
import argparse
import os
import shutil
from pathlib import Path

import drive
from support import add_jobs, workers, device, frontends, root, run, script, windows


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--ci', action='store_true', help='only isolated firmware-free checks')
    parser.add_argument('--games', action='store_true', help='include game tests and downloads')
    parser.add_argument('--opcodes', action='store_true', help='include 2,440,000 CPU vectors')
    parser.add_argument('--cache', type=Path, help='CPU vector cache directory (implies --opcodes)')
    parser.add_argument('--all', action='store_true', help='CI, ROMs, games and CPU vectors')
    parser.add_argument('--ccache', action='store_true', help='cache test object files locally using ccache')
    add_jobs(parser)
    args = parser.parse_args()
    if args.ci and (args.games or args.opcodes or args.cache or args.all):
        parser.error('--ci runs alone and never uses local firmware')

    if args.ccache:
        if not shutil.which('ccache'):
            parser.error('--ccache requires ccache on PATH')
        os.environ['NTV64_CCACHE'] = '1'
    print(f'Running with up to {args.jobs} jobs', flush=True)
    options = ['--jobs', str(args.jobs)]
    if args.ci or args.all:
        script('tests/ci.py', *options, timeout=900)
        if args.ci:
            return

    os.environ.update(SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy')
    os.environ.pop('NTV64_MUTE', None)
    frontends()
    with workers(args.jobs) as submit:
        submit(script, 'tests/raster.py')
        drive.schedule(submit)
        for name in ('keyboard', 'smoke', 'timers', 'banking'):
            submit(script, f'tests/{name}.py')
        submit(device, 'via')
        submit(device, 'sid')
    # Both checks have real-time deadlines.
    run(root / ('monitor/monitor.exe' if windows else 'monitor/monitor'), '--smoke')
    script('test-sound.py')

    if args.games or args.all:
        for game in ('games.d64', 'bitmap.prg', 'scroll.prg', 'space-shooter.prg',
                     'space-shooter-15.prg', 'rocketlnd.prg', 'snake64.prg', 't2048.prg'):
            if not (root / 'games' / game).is_file():
                parser.error(f'Missing games/{game} (see README.md)')
        # Reserve slots for the long monitor scenarios while extras runs
        # its own game pool. No child inherits the entire budget twice.
        scenarios = ('queen', 't2048', 'snake', 'disk', 'scroll', 'shooter', 'rocket', 'bitmap')
        slots = min(len(scenarios), args.jobs // 2)
        with workers(slots + 1) as submit:
            submit(script, 'tests/extras.py', '--jobs', str(args.jobs - slots), timeout=None)
            for name in scenarios:
                submit(script, f'tests/{name}.py', timeout=None)
        script('tests/hashes.py', *options, timeout=None)

    if args.opcodes or args.cache or args.all:
        cache = [args.cache.resolve()] if args.cache else []
        script('tests/opcodes.py', *options, *cache, timeout=None)
    print('Regression suite passed')


if __name__ == '__main__':
    main()
