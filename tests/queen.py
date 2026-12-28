"""Save twice on a private copy and restore in a fresh process."""
import os
import shutil

from support import monitor, root, script, workspace

os.environ.pop('NTV64_TEST_RESTORE', None)
source = root / 'games/queensfootsteps.d64'
if not source.is_file():
    script('games/get-queen.py')
with workspace() as tmp, monitor('QUEEN') as launch:
    disk = tmp / 'queen.d64'
    shutil.copyfile(source, disk)
    launch(disk, '*')
    if not disk.with_suffix('.saves.d64').stat().st_size:
        raise RuntimeError('Empty save disk')
    launch(disk, '*', NTV64_TEST_RESTORE='1')
    if disk.read_bytes() != source.read_bytes():
        raise RuntimeError('The game modified the original disk image')
