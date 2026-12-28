"""Build standalone VIC-II bitmap and sprite probes. Load at $C000 and SYS 49152."""
from pathlib import Path


def build(name, shift=None, rmw=None, mask=0, animate=False, change=None, fld=0, mode=0, clock=31, sprite_x=120,
          ntsc=False, mux=0, edge_color=None, restore_delay=60, move_x=None,
          vertical=None, cancel_y=None):
    """Use FLI when shift is None, otherwise delay the first fetch by shift columns."""
    code = bytearray.fromhex('78 a2 00 8e 15 d0 8e 1a d0 8e 20 d0')

    def emit(data):
        code.extend(bytes.fromhex(data))

    def store(reg, value):
        code.extend([0xa9, value, 0x8d, reg, 0xd0])

    def branch(target):
        delta = target-len(code)-2
        assert -128 <= delta < 128 and target//256 == (len(code)+2)//256
        code.extend([0xd0, delta & 255])

    def delay(clocks):
        if clocks & 1:
            emit('24 02')
            clocks -= 3
        assert clocks >= 0
        code.extend([0xea]*(clocks//2))

    # Eight matrices at $4000-$5fff. Each has a different color pattern.
    for m in range(8):
        loop = len(code)
        code.extend([0xbd, 0xf0+m, 0xcd])
        for page in range(4):
            code.extend([0x9d,0,0x40+m*4+page])
        code.append(0xe8)
        branch(loop)
    assert len(code) < 256
    code.extend([0x4c,0,0xc1])
    code.extend(bytes(256-len(code)))
    loop = len(code)
    emit('bd 00 cf')
    for page in range(32):
        code.extend([0x9d,0,0x60+page])
    code.append(0xe8)
    branch(loop)
    emit('ad 00 dd 29 fc 09 02 8d 00 dd')  # VIC bank 1
    store(0x16,8)
    if vertical:
        # Open the display once before the lock. A row-count switch
        # can skip both border comparisons on subsequent frames.
        store(0x11,0x3b)
        emit('a9 28 cd 12 d0 d0 fb a9 e6 cd 12 d0 d0 fb')
    if mode:
        for reg, color in enumerate((6,14,2,5)):
            store(0x21+reg,color)
        emit("a2 27 a9 07 9d 00 d8 ca 10 fa")
    if change:
        reg, clock = change
        for i in range(2):
            store(2*i, sprite_x+6*i)
            store(2*i+1,60)
            store(0x27+i,2+5*i)
        if cancel_y is not None:
            store(0x17,3)
        if reg in (0x25,0x26):
            store(0x1c,3)
        store(0x25,5)
        store(0x26,1)
        emit('a9 80 8d f8 43 8d f9 43')
    elif rmw is not None:
        for i in range(8):
            store(1+2*i,50)
    emit('4c 00 c2')
    code.extend(bytes(512-len(code)))

    # Lock onto a line boundary using two raster reads.
    if mux:
        emit('a9 e6 cd 12 d0 d0 fb')
        store(0x15,0)
        for i in range(2):
            store(2*i,sprite_x+6*i)
            store(2*i+1,60)
            store(0x27+i,2+5*i)
    emit('a9 f9 cd 12 d0 d0 fb' if ntsc else '2c 11 d0 10 fb')
    store(0x18,8)
    initial = 0x3a if rmw == 0xee else 0x3c
    store(0x11,vertical[1] if vertical else initial if shift is not None else 0x3b)
    if animate:
        # Advance the fine scroll once per frame before the raster lock.
        emit("ad 16 d0 18 69 01 29 07 09 08 8d 16 d0")
    if ntsc:
        # Polling line 249 leaves seven possible phases. Start the first
        # read on clocks 1..7 of line 250. Even the last retry locks on
        # line 262 before the counter holds for one clock at frame wrap.
        delay(45)
    align = len(code)
    emit('ea ad 12 d0')
    # The synchronizer samples one clock short of a full line.
    line = 65 if ntsc else 63
    delay(60 if ntsc else 58)
    emit('cd 12 d0')
    if ntsc:
        # Each failed pair takes 129 clocks, moving the next attempt one
        # clock earlier over two 65-clock lines. Lock before line 50.
        emit('f0 1e')
        delay(54)
        code.extend([0x4c,align&255,0xc2])
        delay(6)
    else:
        branch(align)
    waits = [('2c 11 d0',0x10), ('cd 12 d0',0xf0)]
    for read, op in (waits[1:] if ntsc else waits):
        if op == 0xf0:
            emit('a9 32')
        wait = len(code)
        emit(read)
        code.extend([op,31 if ntsc else 30])
        delay(56 if ntsc else 54)
        code.extend([0x4c,wait&255,0xc2])

    # Arrive on line 50 after cycle 18.
    if vertical:
        y,initial = vertical
        # One or 25 bad lines since the lock. DEX/BNE takes 1276
        # clocks including LDX, with no branch across a page.
        n = (y-50)*line-18-(25 if y==247 else 1)*43+clock-6
        while n>1300:
            emit('a2 ff ca d0 fd')
            n -= 1276
        delay(n)
        store(0x11,initial^8)
    elif fld:
        # Postpone the next bad line (59) one row at a time, starting
        # at clock 56 on line 58. The first fetch stole 43 clocks.
        delay(8*line-18-43+56-6)
        for n in range(fld):
            if n:
                delay(line-6)
            store(0x11,0x38+((4+n)&7))
    elif mode:
        # Change bitmap mode on line 52 and restore it one line later.
        delay(2*line-18-43+clock-6)
        store(0x11,mode)
        delay(line-6)
        store(0x11,0x3b)
    elif ntsc and change and cancel_y is None and reg in (0x15, 0x17):
        # Time either sprite enable or Y expansion on the matching
        # raster (60), with the other register already set.
        store(0x17 if reg==0x15 else 0x15,3)
        delay(10*line-18-86+clock-12)
        store(reg,3)
        emit('a9 78 cd 12 d0 d0 fb')
        store(0x15,0)
        store(0x17,0)
    elif change:
        # Target line 61 after two bad lines and two sprite DMA slots.
        collision = reg in (0x1e,0x1f)
        if collision:
            emit('ad 1e d0 ad 1f d0 a9 06 8d 19 d0')  # clear latches and IRQs
        store(0x15,3)
        # Two adjacent sprite slots leave 58 CPU clocks per NTSC line.
        delay((cancel_y or 0)*58+11*line-18-86-7+clock-12-(14 if collision else 0))
        if collision:
            # Reuse the completed startup code for two reads eight
            # clocks apart and the pending collision interrupt flags.
            emit(f'ea ad {reg:02x} d0 8d 00 c1 ad {reg:02x} d0 8d 01 c1')
            emit('ad 19 d0 29 06 8d 02 c1')
        else:
            store(reg,move_x if move_x is not None else {0x16:0,0x17:0,0x27:1}.get(reg,3))
        emit('4c 80 c4' if ntsc else '4c 00 c4')
        code.extend(bytes((1152 if ntsc else 1024)-len(code)))
        delay(restore_delay)
        store(reg,sprite_x if move_x is not None else {0x16:8,0x17:3,0x27:2}.get(reg,0))
        delay(800)
        store(0x15,0)
        if mux:
            # Reuse both sprite channels twice below the original pair.
            for y, x in ((100, mux), (175, 240-mux)):
                emit(f'a9 {y-5:02x} cd 12 d0 d0 fb')
                for i in range(2):
                    store(2*i,x+10*i)
                    store(2*i+1,y)
                    store(0x27+i,(y//10+i)&15)
                store(0x15,3)
    elif rmw is not None:
        # Enabling sprites before alignment also matches Y on line 306
        # and introduces unrelated stalls during the raster lock.
        store(0x15,mask)
        delay(line-18+14+shift-12)
        code.extend([rmw,0x11,0xd0])
        emit("4c 00 c4" if ntsc else "4c 00 c3")
        code.extend(bytes((1024 if ntsc else 768)-len(code)))
        store(0x15,0)
    elif shift is not None:
        delay(line-18+14+shift-6)
        store(0x11,0x3b)
    else:
        # Line 51 is a normal bad line (43 stolen cycles). Starting on
        # line 52, change the matrix and write YSCROLL on cycle 14.
        write_clocks = 25 if ntsc else 23
        delay(2*line-18+14-43-write_clocks)
        for y in range(1,200):
            store(0x18,8+16*(y&7))
            # PHA/PLA, then INC $10,X (X=0) or two NOPs. Both delays
            # fit in four bytes so the 199 unrolled rows fit below $CDF0.
            emit("48 68 f6 10" if ntsc else "48 68 ea ea")
            store(0x11,0x38+((51+y)&7))
    emit('4c 00 c2')
    assert len(code) <= 0xdf0
    code.extend(bytes(0xdf0-len(code)))
    ramp = [6,14,3,13,1,7,10,8,2,9,11,12,15,5,4,0]
    code.extend((ramp[x%16]<<4)|ramp[(x+5)%16] for x in range(272))
    if edge_color is not None:
        # Last cell of the second matrix row, shown on line 61.
        code[0xdf0+79] = edge_color
    code.extend([0x18,0x3c,0x7e,0xff,0xff,0x7e,0x3c,0x18]*32)
    Path(__file__).with_name(name+'.prg').write_bytes(b'\x00\xc0'+code)


if __name__ == '__main__':
    build('vsp', 8)
    build('fli')
