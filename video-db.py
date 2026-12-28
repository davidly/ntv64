"""Print personal ntv64 video database rows for local files."""
import argparse
from pathlib import Path
import zlib

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('standard', type=str.upper, choices=('PAL', 'NTSC'))
parser.add_argument('files', type=Path, nargs='+')
args = parser.parse_args()
for path in args.files:
    if path.stat().st_size > 4 * 1024 * 1024:
        parser.error(f'{path} exceeds the 4 MiB fingerprint limit')
    data = path.read_bytes()
    print(f'{len(data)} {zlib.crc32(data):08x} {args.standard}')
