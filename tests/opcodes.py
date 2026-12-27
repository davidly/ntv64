"""Pack the NMOS SingleStepTests vectors for tests/opcodes.cxx."""
import json
import struct
import subprocess
import sys
from pathlib import Path

root = Path(sys.argv[1])
root.mkdir(parents=True,exist_ok=True)
rev = '2f6980a2d95757486c7bee24355c360e40e2a224'
# JAM halts the processor and has a separate reset test in opcodes.cxx.
jam = {0x02,0x12,0x22,0x32,0x42,0x52,0x62,0x72,0x92,0xb2,0xd2,0xf2}
opcodes = [op for op in range(256) if op not in jam]
registers = struct.Struct('<H5B')
pair = struct.Struct('<HB')
def state(s):
    return registers.pack(s['pc'],s['s'],s['a'],s['x'],s['y'],s['p'])

for op in opcodes:
    path = root/f'{op:02x}.json'
    if not path.exists():
        url = f'https://raw.githubusercontent.com/SingleStepTests/65x02/{rev}/6502/v1/{path.name}'
        temp = path.with_suffix('.tmp')
        subprocess.run(['curl','-fsSL','--retry','2',url,'-o',temp],check=True)
        temp.replace(path)
    records = json.loads(path.read_bytes())
    if len(records)!=10000:
        raise ValueError(path)
    buf = bytearray()
    for record in records:
        a,b=record['initial'],record['final']
        buf.extend(state(a)+state(b))
        buf.extend((len(record['cycles']),len(a['ram']),len(b['ram'])))
        for addr,value in a['ram']+b['ram']:
            buf.extend(pair.pack(addr,value))
    sys.stdout.buffer.write(buf)
