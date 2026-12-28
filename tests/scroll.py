from support import device, monitor, script, workspace

device('sprites')
with monitor('SCROLL') as launch, workspace() as tmp:
    launch('games/scroll.prg')
    launch('games/scroll.prg', NTV64_TEST_MATRIX='1')
    script('tests/scroll-opcodes.py', tmp / 'sort.prg')
    launch(tmp / 'sort.prg', NTV64_TEST_SORT='1')
