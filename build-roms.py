from pathlib import Path
import hashlib
import os

os.chdir(Path(__file__).resolve().parent)
header = '// Generated from local C64 ROM images.\n'
for line in Path('roms/SHA256').read_text().splitlines():
    sha, name = line.split()
    path = Path(name)
    if not path.is_file():
        raise SystemExit(f"Missing {name}. Supply your own authorized firmware files "
                         "listed in roms/SHA256. See README.md for setup.")
    data = path.read_bytes()
    if hashlib.sha256(data).hexdigest() != sha:
        raise SystemExit('Unexpected ROM digest for ' + name)
    header += 'static constexpr unsigned char ' + path.name.split('-')[0] + 'Rom[] = {\n'
    for i in range(0,len(data),32):
        header += ','.join(map(str,data[i:i+32])) + ',\n'
    header += '};\n'
if not Path('roms.hxx').exists() or Path('roms.hxx').read_text() != header:
    Path('roms.hxx').write_text(header)
