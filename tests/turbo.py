"""Exercise Turbo Macro Pro 1.2 on device 8 using the original Style ZIP."""
import argparse
import decimal
from pathlib import Path
import shutil
import tempfile
import zipfile

from cc64 import build, root, run


def check(tmp, exe, image, name, expected, dest):
    work = tmp/name
    work.mkdir()
    (work/'work.d64').write_bytes(image)
    # Keep the author's comments in the host listing. Leading spaces
    # distinguish TMP instructions from labels in the first column.
    lines = (root/'tests/turbo'/f'{name}.asm').read_text(encoding='ascii').splitlines()
    code = [line.partition(';')[0].rstrip() for line in lines]
    (work/'source.asm').write_text(''.join(line+'\n' for line in code if line), encoding='ascii')
    run(work, exe, 'turbo', 'edit', name)
    assembly, _ = run(work, exe, 'turbo', 'assemble', name)
    cycles, output = run(work, exe, 'work.saves.d64', name.upper())
    if '\n'+expected+'\n' not in output or not output.endswith('READY.\n'):
        raise RuntimeError(output)
    if (work/'work.d64').read_bytes()!=image:
        raise RuntimeError('original disk changed')
    if dest:
        shutil.copyfile(work/'work.saves.d64', dest/f'{name}.d64')
    print(f'{name}: assemble and save ~{assembly:,}, run {cycles:,} cycles', flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('archive', type=Path)
    parser.add_argument('--output', type=Path, help='keep local disks in a new directory')
    args = parser.parse_args()
    with zipfile.ZipFile(args.archive) as archive:
        image = archive.read('Turbo_Macro_Pro_Sep06_c64-STYLE/Turbo_Macro_Pro_Sep06.d64')
    if args.output:
        args.output.mkdir()
    decimal.getcontext().prec = 205
    with tempfile.TemporaryDirectory() as work:
        tmp = Path(work).resolve()
        exe = build(tmp)
        for name, expected in [('hello','HELLO, WORLD!'), ('sieve','1899'),
                               ('e',str(decimal.Decimal(1).exp())[:193]), ('ttt','555\n6493')]:
            check(tmp, exe, image, name, expected, args.output)


if __name__ == '__main__':
    main()
