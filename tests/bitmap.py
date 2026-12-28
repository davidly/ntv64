from support import device, monitor

device('sprites')
with monitor('SCROLL', 'BITMAP') as launch:
    launch('games/bitmap.prg')
