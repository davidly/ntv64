"""Run C64 exit-code diagnostics from a local VICE-testprogs checkout."""
import argparse
import hashlib
import os
from pathlib import Path
import subprocess
import sys
import tempfile
from cc64 import build


def report(exe, folder, output):
    tools = ['xcrun'] if sys.platform == 'darwin' else []
    profile = folder/'vice.profdata'
    subprocess.run([*tools, 'llvm-profdata', 'merge', '-sparse',
                    *folder.glob('*.profraw'), '-o', profile], check=True)
    root = Path(__file__).resolve().parents[1]
    sources = [root/name for name in (
        'mos6502.cxx', 'mos6502.hxx', 'ntv64.cxx', 'banking.hxx', 'cartridge.hxx',
        'cia.hxx', 'timers.hxx', 'reu.hxx', 'vic.hxx', 'sid.hxx', 'audio.hxx',
        'drive.hxx', 'd64.hxx', 'keyboard.hxx')]
    options = [exe, '-instr-profile='+str(profile), *sources]
    output.mkdir(parents=True, exist_ok=True)
    summary = subprocess.check_output([*tools, 'llvm-cov', 'report', *options], text=True)
    print(summary)
    (output/'summary.txt').write_text(summary)
    subprocess.run([*tools, 'llvm-cov', 'show', *options, '-format=html',
                    '-output-dir='+str(output)], check=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('suite', type=Path)
    parser.add_argument('--drive-only', action='store_true', help='run only 1541 tests')
    parser.add_argument('--drive-cpu-only', action='store_true', help='run only 1541 CPU tests')
    parser.add_argument('--survey', action='store_true', help='also run known failing probes')
    parser.add_argument('--model', type=Path, help='optional ternary.c64 gen.crt')
    parser.add_argument('--coverage', type=Path, help='write LLVM line coverage and HTML (Clang)')
    args = parser.parse_args()
    if args.coverage and os.name == 'nt':
        parser.error('Use a Clang build on macOS or Linux for coverage.')
    env = dict(os.environ, NTV64_MUTE='1', NTV64_REU='0', NTV64_1541='0',
               NTV64_CIA='6526', NTV64_CIA_CABLE='0', NTV64_VIC='6569')
    passed = failures = known = 0
    with tempfile.TemporaryDirectory() as tmp:
        flags = ()
        if args.coverage:
            os.environ.setdefault('CXX', 'clang++')
            flags = ('-fprofile-instr-generate', '-fcoverage-mapping')
            env['LLVM_PROFILE_FILE'] = str(Path(tmp)/'vice-%m.profraw')
        exe = build(Path(tmp), 'vice.cxx', ('TEST_VICE',), flags)
        cases = Path(__file__).with_name('vice.txt').read_text().splitlines()
        for line in cases:
            if not line or line.startswith('#'):
                continue
            status, cycles, name, *revision = line.split()
            drive_cpu = name.startswith('drive/1541-testsuite/tests/')
            if args.drive_cpu_only and not drive_cpu:
                continue
            if args.drive_only and not name.startswith('drive/'):
                continue
            new_cia = revision[-1:] == ['6526A']
            vic = revision[:-1] if new_cia else revision
            model = vic[0] if vic else '6569'
            env['NTV64_CIA'] = '6526A' if new_cia else '6526'
            if len(vic)>1 or model not in ('6567R8', '6569', '6569R1', '8565'):
                raise ValueError(line)
            case = f'{name} ({" ".join(revision)})' if revision else name
            if status == 'open' and not args.survey:
                continue
            image, _, entry = name.partition('#')
            path = (args.suite/image).resolve(strict=True)
            if drive_cpu:
                entry = '--drive-cpu'
            elif image.startswith('drive/') and path.suffix.lower() == '.prg':
                # Start the second CPU before injecting a standalone PRG.
                disk = Path(tmp) / 'fixture.d64'
                disk.write_bytes((args.suite/'drive/defaults/defaults.d64').read_bytes())
                entry = str(disk)
            if path.suffix.lower() == '.d64':
                # Keep sidecars and changes out of the upstream test suite.
                folder = Path(tmp) / str(passed+failures+known)
                folder.mkdir()
                copy = folder / path.name
                copy.write_bytes(path.read_bytes())
                if entry == 'POLLWP':
                    (folder/'disk2.d64').write_bytes(path.with_name('disk2.d64').read_bytes())
                path = copy
            env['NTV64_1541'] = '1' if name.startswith('drive/') else '0'
            env['NTV64_REU'] = '512' if name.startswith('REU/') else '0'
            p = subprocess.run([exe, path, cycles, *([entry] if entry else [])], cwd=tmp, env=dict(env, NTV64_VIC=model), timeout=60,
                               stdin=subprocess.DEVNULL, capture_output=True, text=True)
            if p.returncode == 0:
                passed += 1
                print('PASS', case)
            elif status == 'open' and p.returncode == 1:
                known += 1
                print('OPEN', case, p.stderr.strip())
            else:
                failures += 1
                print('FAIL', case, p.stderr.strip())
        print(f'{passed} passed, {known} known mismatches, {failures} unexpected failures')
        if args.coverage:
            report(exe, Path(tmp), args.coverage)
        if args.model:
            env['NTV64_REU'] = '0'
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
