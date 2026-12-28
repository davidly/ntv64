"""Exercise GEOS 64 using a personal copy of the CBM Files 1541 archive."""
import argparse
import os
from pathlib import Path
import subprocess
import tempfile
import zipfile

from cc64 import build


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('archive', type=Path)
    parser.add_argument('--output', type=Path, help='new directory for personal working disks')
    args = parser.parse_args()
    if args.output and args.output.exists():
        parser.error('choose a new output directory')
    with zipfile.ZipFile(args.archive) as archive:
        boot = archive.read('GEOS64.D64')
        apps = archive.read('APPS64.D64')
    disks = {'GEOS64.D64': boot}
    env = dict(os.environ, NTV64_MUTE='1', NTV64_1541='1', NTV64_AUTOWARP='1')
    with tempfile.TemporaryDirectory() as tmp:
        exe = build(Path(tmp), 'geos.cxx')
        for mode in ('paint', 'write', 'reopen', 'reu'):
            env['NTV64_REU'] = '512' if mode == 'reu' else '0'
            folder = Path(tmp)/mode
            folder.mkdir()
            (folder/'boot-test.d64').write_bytes(boot)
            (folder/'apps-test.d64').write_bytes(apps)
            subprocess.run([exe, mode], cwd=folder, env=env, check=True,
                           timeout=180, stdin=subprocess.DEVNULL)
            if mode in ('paint', 'write'):
                disks[mode+'.d64'] = (folder/'ready.d64').read_bytes()
            if mode == 'write':
                apps = (folder/'apps-test.saves.d64').read_bytes()
                if b'hello world' not in apps or b'hello world' in disks['write.d64']:
                    raise RuntimeError('geoWrite save verification failed')
    if args.output:
        args.output.mkdir(parents=True)
        for name, data in disks.items():
            (args.output/name).write_bytes(data)


if __name__ == '__main__':
    main()
