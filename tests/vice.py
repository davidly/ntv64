"""Run PAL C64 exit-code diagnostics from a local VICE-testprogs checkout."""
import argparse
import hashlib
import os
from pathlib import Path
import subprocess
import tempfile
from cc64 import build

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('suite', type=Path)
    parser.add_argument('--survey', action='store_true', help='also run known failing probes')
    parser.add_argument('--model', type=Path, help='optional ternary.c64 gen.crt')
    args = parser.parse_args()
    env = dict(os.environ, NTV64_MUTE='1', NTV64_REU='0', NTV64_1541='0',
               NTV64_CIA='6526', NTV64_VIC='6569')
    passed = failures = known = 0
    with tempfile.TemporaryDirectory() as tmp:
        exe = build(Path(tmp), 'vice.cxx', ('TEST_VICE',))
        cases = Path(__file__).with_name('vice.txt').read_text().splitlines()
        for line in cases:
            if not line or line.startswith('#'):
                continue
            status, cycles, name = line.split()
            if status == 'open' and not args.survey:
                continue
            path = (args.suite/name).resolve(strict=True)
            p = subprocess.run([exe, path, cycles], cwd=tmp, env=env, timeout=60,
                               stdin=subprocess.DEVNULL, capture_output=True, text=True)
            if p.returncode == 0:
                passed += 1
                print('PASS', name)
            elif status == 'open' and p.returncode == 1:
                known += 1
                print('OPEN', name, p.stderr.strip())
            else:
                failures += 1
                print('FAIL', name, p.stderr.strip())
        print(f'{passed} passed, {known} known mismatches, {failures} unexpected failures')
        if args.model:
            p = subprocess.run([exe, args.model.resolve(), 'model'], cwd=tmp, env=env,
                               timeout=420, check=True, capture_output=True)
            header, text = p.stdout.decode().splitlines()
            print(header, text.rstrip(), sep='\n')
            if hashlib.sha256(text.encode()).hexdigest() != '55219f27a1fa1098518b90131478610817b7ea5ddef7b6ac34aed168f879e7c6':
                raise RuntimeError('Unexpected ternary.c64 output')
    if failures:
        raise SystemExit(1)

if __name__ == '__main__':
    main()
