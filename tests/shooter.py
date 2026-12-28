from support import device, monitor

device('sprites')
with monitor('SHOOTER') as launch:
    launch('games/space-shooter.prg')
    launch('games/space-shooter-15.prg')
