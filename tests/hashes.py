"""Play local games headlessly and compare video, memory and sound hashes.

Each game runs in PAL and NTSC. Disks run with the host loader and the 1541
ROM instead. Copies in a temporary directory keep saves away from your files.
Record new games, or an intended change, with --update.
"""
import argparse
import hashlib
from pathlib import Path
import os
import shutil
import subprocess
import sys

from support import add_jobs, build, root, script, windows, workers, workspace

fields = ('video', 'memory', 'sound', 'state', 'frames', 'clocks')
# Settings on the host must not alter the machine under test.
settings = ('NTV64_VIC', 'NTV64_1541', 'NTV64_CIA', 'NTV64_CIA_CABLE', 'NTV64_REU',
            'NTV64_VIDEO_DB', 'NTV64_AUTOWARP', 'NTV64_MENU', 'NTV64_PAL')


def find(paths):
    for path in paths:
        files = sorted(path.iterdir()) if path.is_dir() else [path]
        for file in files:
            if (file.suffix.lower() in ('.prg', '.d64', '.crt') and
                    not file.stem.lower().endswith('.saves')):
                yield file


def modes(path):
    if path.suffix.lower() == '.d64':
        return {'host': {'NTV64_VIC': '6569', 'NTV64_1541': '0'},
                '1541': {'NTV64_VIC': '6569', 'NTV64_1541': '1'}}
    return {'pal': {'NTV64_VIC': '6569'}, 'ntsc': {'NTV64_VIC': '6567R8'}}


def read(path):
    """Key each record by content, so another release of a game is new."""
    table = {}
    if path.is_file():
        for line in path.read_text().splitlines():
            if line and line[0] != '#':
                digest, mode, limit, *values = line.split(maxsplit=3 + len(fields))
                table[digest, mode, int(limit)] = values[:-1], values[-1]
    return table


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('paths', nargs='*', type=Path, default=[root / 'games/extras'],
                        help='game files or directories (default games/extras)')
    parser.add_argument('--reference', type=Path, default=root / 'tests/hashes.txt')
    parser.add_argument('--update', action='store_true', help='record the results of this run')
    parser.add_argument('--frames', type=int, default=1500, help='frames per game (default %(default)s)')
    parser.add_argument('--no-sound', action='store_true',
                        help='ignore sound, whose floating point can vary between compilers')
    add_jobs(parser)
    args = parser.parse_args()
    if args.frames < 1:
        parser.error('--frames must be positive')
    reference = read(args.reference)
    games = list(find(args.paths))
    if not games:
        parser.error('no .prg, .d64 or .crt files found')

    results, speeds, failures = {}, [], []
    script('build-roms.py')
    with workspace() as tmp:
        # Fused multiply-add changes SID filter rounding and the sound hashes.
        # MSVC already uses precise floating-point semantics by default.
        flags = () if windows else ('-ffp-contract=off',)
        exe = build(tmp, 'hashes', 'tests/hashes.cxx', 'mos6502.cxx',
                    defines=('NDEBUG', 'MONITOR', 'TEST_ENDURANCE'), sdl=True, flags=flags)

        def play(path, digest, mode, env):
            label = f'{path.name} {mode}'
            clean = {k: v for k, v in os.environ.items() if k not in settings}
            clean.update(env, NTV64_MUTE='1', SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy')
            entry = ['*'] if path.suffix.lower() == '.d64' else []
            with workspace() as folder:
                # Drop a tag such as (NTSC). NTV64_VIC selects the standard.
                copy = folder / ('game' + path.suffix.lower())
                shutil.copyfile(path, copy)
                try:
                    done = subprocess.run([exe, str(args.frames), copy, *entry], env=clean,
                                          capture_output=True, text=True,
                                          timeout=60 + args.frames / 25)
                except subprocess.TimeoutExpired:
                    failures.append(f'{label}: timed out')
                    return
            if done.returncode:
                failures.append(f'{label}: exit {done.returncode} {done.stderr.strip()}')
                return
            *values, speed = done.stdout.split()
            results[digest, mode, args.frames] = values, path.name
            speeds.append((float(speed), label))

        with workers(args.jobs) as submit:
            for path in games:
                digest = hashlib.sha256(path.read_bytes()).hexdigest()[:16]
                for mode, env in modes(path).items():
                    submit(play, path, digest, mode, env)

    ignored = ('sound',) if args.no_sound else ()
    fresh = changed = 0
    for key, (values, name) in sorted(results.items(), key=lambda r: (r[1][1], r[0])):
        if key not in reference:
            fresh += 1
            print(f'NEW {name} {key[1]}: {values[3]} after {values[4]} frames')
            continue
        diff = [f for f, a, b in zip(fields, reference[key][0], values) if a != b and f not in ignored]
        if diff:
            changed += 1
            print(f'CHANGED {name} {key[1]}: {", ".join(diff)}')
    for failure in sorted(failures):
        print('FAILED', failure)
    print(f'{len(results)} runs, {len(results) - fresh - changed} unchanged, {changed} changed, '
          f'{fresh} new, {len(failures)} failed')
    print('Slowest (approximate MHz, runs share the CPU):',
          ', '.join(f'{name} {speed:.0f}' for speed, name in sorted(speeds)[:3]))
    if args.update:
        reference.update(results)
        lines = ['# Written by tests/hashes.py --update. No game data is stored.',
                 '# game SHA-256 prefix, mode, frame limit, ' + ', '.join(fields) + ', filename']
        lines += [' '.join([key[0], key[1], str(key[2]), *values, name])
                  for key, (values, name) in sorted(reference.items(), key=lambda r: (r[1][1], r[0]))]
        with args.reference.open('w', newline='\n') as out:
            out.write('\n'.join(lines) + '\n')
        print('Updated', args.reference)
    return bool(failures or (changed and not args.update))


if __name__ == '__main__':
    sys.exit(main())
