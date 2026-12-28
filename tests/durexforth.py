"""Bootstrap DurexForth, build standalone programs, then check fresh boots."""
import argparse
import decimal
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

from cc64 import build, root, run
from drive import blank_disk


def source(path):
    # PRG load address and PETSCII text, as in the upstream petcat build.
    text = path.read_text(encoding='ascii').replace('|', chr(92))
    return b'AA' + bytes(13 if c==10 else c-32 if 97<=c<=122
                         else c+128 if 65<=c<=90 else c for c in text.encode('ascii'))


def bootstrap(tmp, exe, checkout, kernel):
    if kernel:
        shutil.copyfile(kernel, tmp/'kernel.prg')
    else:
        shutil.copytree(checkout/'asm', tmp/'asm')
        (tmp/'build').mkdir()
        revision = 'unknown'
        if (checkout/'.git').exists():
            revision = subprocess.check_output(
                ['git', 'rev-parse', 'HEAD'], cwd=checkout, text=True)[:7]
        (tmp/'build/version.asm').write_text(
            f'!pet "durexForth {revision}"\n', encoding='ascii')
        subprocess.run([os.environ.get('ACME', 'acme'), '-I', 'asm', 'asm/durexforth.asm'],
                       cwd=tmp, check=True)
        (tmp/'durexforth.prg').rename(tmp/'kernel.prg')
    modules = 'accept asm base debug doloop labels ls open require sys turnkey v wordlist'
    for module in modules.split():
        (tmp/f'{module}.prg').write_bytes(source(checkout/'forth'/f'{module}.fs'))
    (tmp/'work.d64').write_bytes(blank_disk())
    cycles, output = run(tmp, exe, 'forth')
    if '00, OK,00,00' not in output or 'OK!' not in output:
        raise RuntimeError(output)
    print(f'Forth system build: {cycles:,} cycles', flush=True)


def benchmark(tmp, exe, name, expected, dest):
    folder = tmp/name
    folder.mkdir()
    shutil.copyfile(tmp/'work.saves.d64', folder/'work.d64')
    (folder/'src.prg').write_bytes(source(root/'tests/durexforth'/f'{name}.fs'))
    compile_cycles, output = run(folder, exe, 'forth', name.upper())
    if '?' in output or '00, OK,00,00' not in output:
        raise RuntimeError(output)
    cycles, output = run(folder, exe, 'work.saves.d64', name.upper())
    results = output.split('READY.\n')[-1].strip()
    if results != expected:
        raise RuntimeError(output)
    print(f'{name}: compile and save {compile_cycles:,}, run {cycles:,} cycles', flush=True)
    if dest:
        shutil.copyfile(folder/'work.saves.d64', dest/f'{name}.d64')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('checkout', type=Path, help='path to jkotlinski/durexforth')
    parser.add_argument('--kernel', type=Path, help='preassembled kernel instead of invoking ACME')
    parser.add_argument('--output', type=Path, help='keep local D64s in a new directory')
    args = parser.parse_args()
    if args.output:
        args.output.mkdir()
    decimal.getcontext().prec = 205
    with tempfile.TemporaryDirectory() as work:
        tmp = Path(work).resolve()
        exe = build(tmp)
        bootstrap(tmp, exe, args.checkout, args.kernel)
        for name, expected in [('hello','HELLO, WORLD!'), ('sieve','1899'),
                               ('e',str(decimal.Decimal(1).exp())[:193]), ('ttt','555\n6493')]:
            benchmark(tmp, exe, name, expected, args.output)


if __name__ == '__main__':
    main()
