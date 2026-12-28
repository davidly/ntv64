from support import monitor

with monitor('ROCKET') as launch:
    launch('games/rocketlnd.prg')
