"""Download the original GPLv3 disk without replacing an existing image."""
import hashlib
from pathlib import Path
from urllib.request import urlopen

disk = Path(__file__).with_name('queensfootsteps.d64')
url = ('https://raw.githubusercontent.com/MGProduction/The-Queen-s-Footsteps/'
       '03bcd10baa787b6e46145829b5493ac0b7342638/bin/queensfootsteps.d64')
if disk.exists():
    data = disk.read_bytes()
else:
    with urlopen(url, timeout=60) as response:
        data = response.read()
if hashlib.sha256(data).hexdigest() != 'e405cfa4e15586991d940554b63e3473ec517a4326eee812f9dd960fa70e4b7a':
    raise SystemExit(f'Unexpected disk image for {disk}')
if not disk.exists():
    with disk.open('xb') as output:
        output.write(data)
