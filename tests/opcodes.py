"""Run the NMOS SingleStepTests vectors for tests/opcodes.cxx."""
import argparse
from concurrent.futures import ProcessPoolExecutor
from itertools import repeat
import json
import struct
import subprocess
import tempfile
import time
from urllib.request import urlopen
from pathlib import Path

from support import add_jobs, build, workspace

rev = '2f6980a2d95757486c7bee24355c360e40e2a224'
# JAM halts the processor and has a separate reset test in opcodes.cxx.
jam = {0x02,0x12,0x22,0x32,0x42,0x52,0x62,0x72,0x92,0xb2,0xd2,0xf2}
opcodes = [op for op in range(256) if op not in jam]
registers = struct.Struct('<H5B')
pair = struct.Struct('<HB')


def state(s):
    return registers.pack(s['pc'],s['s'],s['a'],s['x'],s['y'],s['p'])


def vectors(root, op):
    path = root / f'{op:02x}.json'
    if not path.exists():
        url = f'https://raw.githubusercontent.com/SingleStepTests/65x02/{rev}/6502/v1/{path.name}'
        for attempt in range(3):
            try:
                with urlopen(url, timeout=60) as response:
                    data = response.read()
                break
            except OSError:
                if attempt == 2:
                    raise
                time.sleep(2 ** attempt)
        with tempfile.TemporaryDirectory(dir=root) as tmp:
            download = Path(tmp) / path.name
            download.write_bytes(data)
            download.replace(path)
    records = json.loads(path.read_bytes())
    if len(records) != 10000:
        raise ValueError(path)
    buf = bytearray()
    for record in records:
        a, b = record['initial'], record['final']
        buf.extend(state(a) + state(b))
        buf.extend((len(record['cycles']), len(a['ram']), len(b['ram'])))
        for addr, value in a['ram'] + b['ram']:
            buf.extend(pair.pack(addr, value))
    return buf


def batches(cache, jobs):
    if jobs == 1:
        for op in opcodes:
            yield vectors(cache, op)
        return
    # Limit packed buffers in flight and retain opcode order for diagnostics.
    # Keep the worker count within the Windows process pool limit.
    count = min(jobs, 61)
    with ProcessPoolExecutor(max_workers=count) as pool:
        for start in range(0, len(opcodes), count * 4):
            batch = opcodes[start:start + count * 4]
            yield from pool.map(vectors, repeat(cache), batch)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('cache', nargs='?', type=Path,
                        default=Path.home() / '.cache/ntv64/6502-2f6980a')
    add_jobs(parser)
    args = parser.parse_args()
    cache = args.cache
    cache.mkdir(parents=True, exist_ok=True)
    with workspace() as tmp:
        exe = build(tmp, 'cpu', 'tests/opcodes.cxx', 'mos6502.cxx', defines=('TEST_6502',))
        with subprocess.Popen([exe], stdin=subprocess.PIPE) as cpu:
            for data in batches(cache, args.jobs):
                cpu.stdin.write(data)
            cpu.stdin.close()
            if cpu.wait(timeout=60):
                raise SystemExit('CPU vector test failed')


if __name__ == '__main__':
    main()
