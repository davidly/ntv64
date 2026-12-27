// Run the real CPU, CIA and VIC together, without the ROM's IRQ handler.
#define main console_main
#include "../ntv64.cxx"
#undef main
#include <cassert>

static void prepare() {
    vic::capture=true;
    reset();
    vic::mos8565=vic::mos6569r1=false;
    memory[1]=0x35;
    memory[0]=0x2f;
    cpu.pc=0x2000;
    cpu.fInterruptDisable=true;
    memset(memory+cpu.pc,0xea,12000);
    memory[0xd011]=0x1b;
    cia::chips[0].timers[0].control=1;
}
static unsigned step(unsigned offset, int op) {
    prepare();
    cpu.emulate(51*63); // pass the line 48 enable latch
    vic::phase=51*63+offset;
    cpu.pc=0x2000;
    memory[0x2000]=op;
    memory[0x2001]=0xff;
    memory[0x2002]=0x40;
    cpu.x=1;
    auto& timer=cia::chips[0].timers[0];
    unsigned before=timer.count;
    auto elapsed=cpu.emulate(1);
    assert(before-timer.count==elapsed);
    assert(vic::phase==51*63+offset+elapsed);
    return elapsed;
}
static void spritesOn(unsigned mask,int y) {
    memory[0xd015]=mask;
    for (int i=0;i<8;++i) memory[0xd001+2*i]=y;
}

// A NOP stream has no writes to hide BA warning clocks. Measure the
// difference between elapsed PAL clocks and instructions retired.
static unsigned lostClocks(unsigned mask,unsigned expand=0,bool screen=false) {
    prepare();
    memory[0xd011]=screen ? 0x1b : 0;
    spritesOn(mask,100);
    memory[0xd017]=expand;
    unsigned ticks=cpu.emulate(248*63);
    assert(ticks==vic::phase && ticks==65535u-cia::chips[0].timers[0].count);
    return ticks-2*(cpu.pc-0x2000);
}
static void spriteTests() {
    for (int i=0;i<8;++i) {
        assert(lostClocks(1<<i)==21*5);
        assert(lostClocks(1<<i,1<<i)==42*5);

        // PAL sprite 0 requests BA at cycle 55. Subsequent pairs
        // follow every two clocks, wrapping to line 101 for slots 3..7.
        prepare();
        spritesOn(1<<i,100);
        vic::phase=100*63+52;
        for (int j=0;j<=i;++j) assert(cpu.emulate(1)==2);
        assert(vic::phase==100*63+54+2*i);
        assert(cpu.emulate(1)==7);
        assert(cpu.emulate(1)==2);
    }
    assert(lostClocks(3)==21*7);
    assert(lostClocks(5)==21*9);
    assert(lostClocks(9)==21*10);
    assert(lostClocks(255)==21*19);
    assert(lostClocks(255,0,true)==25*43+21*19);

    prepare();
    spritesOn(1,100);
    vic::phase=100*63+51;
    memory[cpu.pc]=0x8d; // STA completes in the first warning cycle
    assert(cpu.emulate(1)==4);
    assert(cpu.emulate(1)==6);
    prepare();
    spritesOn(255,51);
    cpu.emulate(50*63);
    vic::phase=51*63+10;
    assert(cpu.emulate(1)==64); // BA stays low from bad line into sprite 7
    assert(vic::phase==52*63+11);

    prepare();
    spritesOn(1,100);
    vic::phase=100*63+54;
    assert(cpu.emulate(1)==7);
    memory[0xd015]=0;
    memory[0xd001]=200; // disabling display does not abort active DMA
    unsigned pc=cpu.pc;
    unsigned elapsed=cpu.emulate(22*63);
    assert(elapsed-2*(cpu.pc-pc)==20*5);
    // A store to $d015 during cycle 55 is visible at the second Y
    // comparison in cycle 56. The same write one clock later misses it.
    for (int late=0;late<=1;++late) {
        prepare();
        spritesOn(0,100);
        vic::phase=100*63+51+late;
        cpu.a=1;
        memory[cpu.pc]=0x8d;
        memory[cpu.pc+1]=0x15;
        memory[cpu.pc+2]=0xd0;
        assert(cpu.emulate(1)==4);
        assert(cpu.emulate(1)==(late ? 2 : 6));
    }
    // Only the low eight bits of the PAL raster take part in Y compare.
    prepare();
    spritesOn(1,20);
    vic::phase=276*63+54;
    assert(cpu.emulate(1)==7);
    puts("Sprite DMA passed: eight slots, overlap, expansion, writes and bad lines");
}
// Prime DEN, the border comparators and the matrix row before positioning
// a timed CPU probe. The NOP stream leaves the registers unchanged.
static void position(unsigned line,unsigned clock) {
    cpu.emulate(line*63);
    vic::phase=line*63+clock;
    cpu.pc=0x2000;
}
static int dot(int line,int x) { return (line-vic::firstLine)*vic::width+vic::left+x; }
static void completeFrame() {
    auto start=vic::frames;
    for (int i=0;i<320 && vic::frames==start;++i) cpu.emulate(63);
    assert(vic::frames==start+1);
}

// Write two colors during one scanline, from separate CPU slices. A PAL
// line starts at VIC X=404, wraps at 504, and the picture begins at X=24.
static void colorBars() {
    prepare();
    memory[0xd01a]=1;
    memory[0xd018]=0x12;
    memory[0xd016]=8;
    memory[0xd021]=2;
    position(100,20);
    cpu.a=5;
    const uint8_t code[]={0x8d,0x21,0xd0,0xa9,7,0x8d,0x21,0xd0};
    memcpy(memory+cpu.pc,code,sizeof code);
    cpu.emulate(4);
    cpu.emulate(6);
    completeFrame();
    const auto& image=vic::picture();
    for (int x=0;x<320;++x)
        assert(image[dot(100,x)]==(x<61 ? 2 : x<109 ? 5 : 7));
}
static void horizontalEffects() {
    // Polling programs can produce color bars without enabling raster IRQs.
    prepare();
    memory[0xd020]=3;
    cpu.a=6;
    vic::phase=30*63+20;
    memory[cpu.pc]=0x8d;
    memory[cpu.pc+1]=0x20;
    memory[cpu.pc+2]=0xd0;
    completeFrame();
    for (int x=0;x<384;++x)
        assert(vic::picture()[dot(30,x-32)]==(vic::border|(x<93 ? 3 : 6)));

    // Change horizontal scroll by one dot halfway through a repeating glyph.
    prepare();
    memory[0xd018]=0x12;
    memory[0xd016]=8;
    memset(memory+0x800,0xaa,8);
    memset(memory+0xd800,1,1000);
    cpu.a=9;
    position(100,20);
    memory[cpu.pc]=0x8d;
    memory[cpu.pc+1]=0x16;
    memory[cpu.pc+2]=0xd0;
    completeFrame();
    for (int x=0;x<320;++x)
        assert(bool(vic::picture()[dot(100,x)]&vic::foreground)==((x&1)==(x>=64)));

    // Two solid sprites overlap x=56..79. Read and clear the collision
    // latch before the row ends, then verify the remaining dots keep the new color.
    prepare();
    memory[0xd018]=0x12;
    memory[0x7f8]=memory[0x7f9]=0x30;
    memset(memory+0xc00,0xff,3);
    memory[0xd000]=memory[0xd002]=80;
    spritesOn(3,99);
    memory[0xd027]=5;
    position(100,20);
    cpu.a=7;
    const uint8_t code[]={0x8d,0x27,0xd0,0xad,0x1e,0xd0};
    memcpy(memory+cpu.pc,code,sizeof code);
    cpu.emulate(4);
    assert(memory[0xd01e]==3);
    cpu.emulate(4);
    assert(cpu.a==3 && memory[0xd01e]==0);
    completeFrame();

    for (int x=56;x<80;++x)
        assert(vic::completed()[dot(100,x)]==(x<61 ? 6 : 8));
    puts("Mid-line background, border, scroll, sprite color and collision checks passed");
}

static void storeAt(unsigned line,unsigned clock,uint16_t address,uint8_t value) {
    position(line,clock-4);
    cpu.a=value;
    memory[cpu.pc]=0x8d;
    memory[cpu.pc+1]=address&255;
    memory[cpu.pc+2]=address>>8;
    memory[cpu.pc+3]=0x4c;
    memory[cpu.pc+4]=3;
    memory[cpu.pc+5]=0x20;
    assert(cpu.emulate(4)==4);
    assert(vic::phase==line*63+clock);
}

// The first expanded line normally repeats. Clearing expansion in cycle
// 14 advances three bytes, cycle 15 crunches to one, and cycle 16 repeats.
static void spriteFetchTests() {
    for (int clock=14;clock<=16;++clock) {
        prepare();
        memory[0xd018]=0x12;
        memory[0xd016]=8;
        memory[0xd000]=80;
        memory[0xd017]=1;
        memory[0xd027]=7;
        memory[0x7f8]=0x30;
        memory[0xc00]=0x80;
        memory[0xc01]=0x40;
        memory[0xc03]=0x20;
        spritesOn(1,99);
        storeAt(100,clock,0xd017,0);
        completeFrame();
        int offset=clock==14 ? 2 : clock==15 ? 1 : 0;
        for (int x=0;x<8;++x)
            assert(vic::completed()[dot(101,56+x)]==(x==offset ? 8 : 0));
    }

    // A write after DMA must not change any of the three fetched bytes.
    for (int slot=0;slot<8;++slot) {
        prepare();
        memory[0xd018]=0x12;
        memory[0xd016]=8;
        memory[0xd000+2*slot]=80;
        memory[0xd027+slot]=7;
        memory[0x7f8+slot]=0x30;
        memory[0xc00]=memory[0xc01]=memory[0xc02]=0xff;
        spritesOn(1<<slot,99);
        cpu.emulate(100*63+18);
        cpu.pc=0x2000;
        cpu.a=0;
        for (int i=0;i<3;++i) {
            memory[cpu.pc]=0x8d;
            memory[cpu.pc+1]=i;
            memory[cpu.pc+2]=0x0c;
            cpu.emulate(4);
        }
        completeFrame();
        for (int x=56;x<80;++x) assert(vic::completed()[dot(100,x)]==8);
    }
    // Crunch from base 0 to 1. The next 42 rows walk through offsets
    // 1,4,...,61,0,3,...,60. Offset 63 is data, not a stop marker.
    prepare();
    memory[0xd018]=0x12;
    memory[0xd016]=8;
    memory[0xd000]=80;
    memory[0xd017]=1;
    memory[0xd027]=7;
    memory[0x7f8]=0x30;
    for (int n=0;n<64;++n) memory[0xc00+n]=n+1;
    spritesOn(1,99);
    storeAt(100,15,0xd017,0);
    completeFrame();
    for (int row=0;row<44;++row) {
        int base=row ? (1+3*(row-1))%64 : 0;
        for (int byte=0;byte<3;++byte) {
            int bits=0;
            for (int i=0;i<8;++i)
                bits=2*bits+!!vic::completed()[dot(100+row,56+8*byte+i)];
            assert(bits==(row==43 ? 0 : (base+byte)%64+1));
        }
    }

    // Slot 0 has fetched at 58-59. Switch screen pages at cycle 63,
    // before slot 7's pointer fetch on the following line.
    prepare();
    memory[0xd016]=8;
    memory[0xd018]=0x12;
    memory[0x7f8]=memory[0x7ff]=0x30;
    memory[0xbf8]=memory[0xbff]=0x31;
    memory[0xc00]=0x80;
    memory[0xc40]=0x40;
    memory[0xd000]=80;
    memory[0xd00e]=120;
    spritesOn(0x81,100);
    position(100,54);
    cpu.a=0x22;
    memory[cpu.pc]=0x8d;
    memory[cpu.pc+1]=0x18;
    memory[cpu.pc+2]=0xd0;
    assert(cpu.emulate(1)==9);
    completeFrame();
    assert(vic::completed()[dot(101,56)] && !vic::completed()[dot(101,57)]);
    assert(!vic::completed()[dot(101,96)] && vic::completed()[dot(101,97)]);
    puts("Sprite counter wrap, DMA termination and split pointer fetches passed");
    puts("Sprite fetches passed: eight slots, late writes and cycles 14-16");
}

static void reloadTests() {
    for (int i=0;i<8;++i) {
        int pointer=(456+16*i)%504;
        for (int match:{14,15}) {
            prepare();
            auto& sh=vic::pipe.shift[i];
            auto& data=vic::dma.lineData(i<3 ? 101 : 100);
            data.visible=1<<i;
            data.bytes[i][0]=0x81;
            data.bytes[i][1]=0x23;
            data.bytes[i][2]=0x45;
            int x=(404+pointer+match)%504;
            memory[0xd000+2*i]=x;
            memory[0xd010]=(x>>8)<<i;
            sh.armed=true;
            sh.remaining=24;
            sh.bits=0x200000;
            vic::pipe.spriteTime=pointer;
            vic::paint(100,pointer+10);
            assert(sh.remaining==21 && sh.index==2); // last dot held
            vic::paint(100,pointer+12);
            assert(!sh.remaining && !sh.bits);
            vic::paint(100,pointer+15);
            assert(!sh.remaining && sh.bits==0x812345);
            vic::paint(100,pointer+16);
            assert(sh.remaining==(match==15 ? 23 : 0));
            assert(sh.bits==(match==15 ? 0x02468a : 0x812345));
        }
    }
    puts("Reload hold, stop, transfer and X restart passed for all eight sprites");
}

static void revisionTests() {
    for (bool modern:{false,true}) {
        for (int reg:{0xd020,0xd021}) {
            prepare();
            vic::mos8565=modern;
            memory[0xd018]=0x12;
            memory[0xd016]=8;
            memory[0xd021]=2;
            storeAt(100,24,reg,5);
            completeFrame();
            auto& bg=vic::picture();
            assert(bg[dot(100,59)]==2);
            assert(bg[dot(100,60)]==(modern && reg==0xd021 ? 15 : 2));
            assert(bg[dot(100,61)]==(reg==0xd021 ? 5 : 2));
        }
        for (int reg:{0xd01b,0xd01c,0xd027,0xd01d}) {
            prepare();
            vic::mos8565=modern;
            memory[0xd018]=0x12;
            memory[0xd000]=80;
            memory[0xd027]=7;
            memory[0xd026]=3;
            memory[0x7f8]=0x30;
            memset(memory+0xc00,255,63);
            spritesOn(1,99);
            if (reg==0xd01b) {
                memory[0xd016]=8;
                memset(memory+0x800,255,8);
            }
            storeAt(100,24,reg,reg==0xd027 ? 7 : 1);
            completeFrame();
            auto& layer=vic::completed();
            if (reg==0xd01b) {
                for (int x=56;x<80;++x)
                    assert(layer[dot(100,x)]==(x<66 ? 8 : 0));
                assert(memory[0xd01f]&1);
            } else if (reg==0xd027) {
                assert(layer[dot(100,60)]==(modern ? 16 : 8));
                assert(layer[dot(100,61)]==8);
            } else if (reg==0xd01c) {
                for (int x=56;x<80;++x)
                    assert(layer[dot(100,x)]==(x<(modern ? 66 : 68) ? 8 : 4));
            } else {
                assert(layer[dot(100,93)]==8 && !layer[dot(100,94)]);
            }
        }
    }
    puts("6569 and 8565 color, gray dot, multicolor and expansion timing passed");
}

static void halfClockTests() {
    prepare();
    memory[0xd018]=0x12;
    for (int i=0;i<8;++i) {
        vic::SpriteDMA probe{};
        probe.active=1<<i;
        unsigned dot=(57+2*i)%63, row=i<3 ? 99 : 100;
        memory[0x7f8+i]=0x30;
        probe.access(row,dot,0);
        assert(probe.pointer[i]==0x30 && probe.mc[i]==0);
        memory[0x7f8+i]=0x31;
        auto bytes=probe.lineData(100).bytes[i];
        for (unsigned b=0;b<3;++b) {
            memory[0xc00+b]=0x51+b;
            probe.access(row,dot+(b+1)/2,(b+1)%2);
            memory[0xc00+b]=0;
            assert(probe.mc[i]==b+1);
        }
        assert(bytes[0]==0x51 && bytes[1]==0x52 && bytes[2]==0x53);
    }
    puts("Sprite half-clocks passed for all eight pointers and 24 data bytes");
}

// Store to sprite 0's position before, during and after its 24-bit stream.
static void xTests() {
    auto start=[](int x) {
        prepare();
        memory[0xd018]=0x12;
        memory[0xd016]=8;
        memory[0xd000]=x;
        memory[0xd010]=x>>8;
        memory[0xd027]=7;
        memory[0x7f8]=0x30;
        memset(memory+0xc00,255,63);
        spritesOn(1,99);
    };
    // Cycle 24 ends just before X=92. A match one dot earlier
    // survives the store, while one dot later uses the new position.
    for (int x:{91,93}) {
        start(x);
        storeAt(100,24,0xd000,160);
        completeFrame();
        assert(bool(vic::completed()[dot(100,67)])==(x==91));
        assert(bool(vic::completed()[dot(100,136)])==(x==93));
    }
    for (int clock:{20,25,32}) {
        start(80);
        storeAt(100,clock,0xd000,160);
        completeFrame();
        int first=clock==20 ? 136 : 56;
        for (int x=0;x<320;++x) {
            assert(bool(vic::completed()[dot(100,x)])==(x>=first && x<first+24));
            assert(bool(vic::completed()[dot(101,x)])==(x>=136 && x<160));
        }
    }
    // Four dots per pair. The store lands three dots into pair 01.
    start(89);
    memory[0xd01c]=memory[0xd01d]=1;
    memory[0xd025]=2;
    memory[0xd026]=4;
    memset(memory+0xc00,0x6c,3); // 01 10 11 00
    storeAt(100,24,0xd000,160);
    completeFrame();
    const int colors[]={3,8,5,0};
    for (int x=0;x<320;++x) {
        int expected=x>=65 && x<113 ? colors[((x-65)/4)%4] : 0;
        assert(vic::completed()[dot(100,x)]==expected);
    }
    // A new target behind the beam is missed until the following row.
    start(160);
    storeAt(100,25,0xd000,64);
    completeFrame();
    for (int x=0;x<320;++x) assert(!vic::completed()[dot(100,x)]);
    assert(vic::completed()[dot(101,40)]);
    start(80);
    storeAt(100,32,0xd010,1);
    completeFrame();
    assert(!vic::completed()[dot(100,312)]);
    assert(vic::completed()[dot(101,312)]);
    // PAL X wraps after 503, so the last eight values never match.
    for (int x:{503,504,511}) {
        start(x);
        memory[0xd01d]=1;
        completeFrame();
        assert(bool(vic::completed()[dot(100,0)])==(x==503));
    }
    puts("Sprite X passed: before, during, after, missed matches, high bit and PAL wrap");
}

static void borders() {
    // Move the closing comparison from X=344 to X=335 just after
    // the narrow edge. The missed comparison survives the line boundary.
    for (int cycle=55;cycle<=57;++cycle) {
        prepare();
        memory[0xd016]=8;
        memory[0xd020]=2;
        memory[0xd021]=5;
        memory[0xd018]=0x12;
        memory[0x7fa]=0x30;
        memset(memory+0xc00,255,63);
        memory[0xd004]=88; // 256+88 = first pixel of right border
        memory[0xd010]=4;
        memory[0xd029]=7;
        spritesOn(4,99);
        storeAt(100,cycle,0xd016,0);
        completeFrame();
        bool open=cycle==56;
        auto& image=vic::picture();
        assert(bool(image[dot(100,320)]&vic::border)==!open);
        assert(bool(image[dot(101,-1)]&vic::border)==!open);
        assert(image[dot(101,311)]&vic::border);
        assert(image[dot(102,-1)]&vic::border);
        assert(vic::completed()[dot(100,320)]==8);
    }
    for (int cycle=16;cycle<=18;++cycle) {
        prepare();
        memory[0xd016]=0;
        storeAt(100,cycle,0xd016,8);
        completeFrame();
        assert(bool(vic::picture()[dot(100,160)]&vic::border)==(cycle==17));
    }
    // Switch to 24 rows after the early bottom comparison. The border
    // stays open through the bottom of this frame and top of the next.
    prepare();
    memory[0xd016]=8;
    memory[0xd021]=6;
    memory[0xd018]=0x12;
    memory[0x7f8]=0x30;
    memset(memory+0xc00,255,63);
    memory[0xd000]=50;
    memory[0xd027]=4;
    spritesOn(1,252);
    memory[0x3fff]=0x80; // idle data visible through the lower border
    storeAt(248,30,0xd011,0x13);
    completeFrame();
    assert(vic::picture()[dot(253,26)]==6);
    assert(vic::picture()[dot(253,24)]==vic::foreground);
    assert(vic::completed()[dot(253,26)]==5);
    memory[0xd011]=0x1b;
    completeFrame();
    assert(vic::picture()[dot(30,161)]==6);
    assert(vic::picture()[dot(251,160)]&vic::border);
    puts("Borders passed: cycles 16-18 and 55-57, open sides, top, bottom and sprites");
}

static void fetchTiming() {
    // Character column 8 is fetched in cycle 24 and reaches the picture
    // at X=88. A store at the end of that cycle is already too late.
    for (int clock=23;clock<=24;++clock) {
        prepare();
        memory[0xd016]=8;
        memory[0xd018]=0x12;
        memset(memory+0xd800,1,1000);
        storeAt(100,clock,0x801,0xff);
        completeFrame();
        for (int x=0;x<320;++x)
            assert(bool(vic::picture()[dot(100,x)]&vic::foreground)==(x>=(clock==23 ? 64 : 72)));
    }
    // The glyph is fetched every line, but color is retained for the
    // remaining rows after the matrix fetch on line 99.
    prepare();
    memory[0xd016]=8;
    memory[0xd018]=0x12;
    memset(memory+0x800,255,8);
    memset(memory+0xd800,1,1000);
    storeAt(100,24,0xd800+6*40+30,5);
    completeFrame();
    assert(vic::picture()[dot(100,240)]==(vic::foreground|1));
    assert(vic::picture()[dot(106,240)]==(vic::foreground|1));
    completeFrame();
    assert(vic::picture()[dot(100,240)]==(vic::foreground|5));
    puts("Fetch pipeline passed: timed glyph writes and latched color RAM");
}

static void demo() {
    reset();
    assert(loadProgram("games/raster.prg"));
    auto frame=[] {
        auto old=vic::frames;
        for (int i=0;i<20 && vic::frames==old;++i) runSlice();
        assert(vic::frames==old+1);
    };
    for (int i=0;i<6;++i) frame();
    auto previous=vic::picture();
    frame();
    int changes=0;
    for (int y=20;y<250;++y) for (int x=0;x<384;++x) {
        int i=384*y+x;
        assert((vic::picture()[i]&15)==(previous[i+384]&15));
        if (x && (vic::picture()[i]&15)!=(vic::picture()[i-1]&15)) ++changes;
    }
    assert(changes>300);
    puts("PAL demo passed: horizontal color bars advance one line per frame");

    reset();
    assert(loadProgram("games/borders.prg"));
    for (int i=0;i<6;++i) frame();
    // Verify both edges for several frames so a one-clock drift is visible.
    for (int i=0;i<8;++i) {
        frame();
        auto& image=vic::picture();
        for (int line=23;line<=41;++line) {
            assert(!(image[dot(line,-12)]&vic::border));
            assert(!(image[dot(line,335)]&vic::border));
        }
        assert(image[dot(43,335)]&vic::border);
        assert(image[dot(265,160)]==6);
    }
    puts("Border demo passed: synchronized side and vertical openings");

    reset();
    assert(loadProgram("games/crunch.prg"));
    for (int i=0;i<6;++i) frame();
    for (int i=0;i<8;++i) {
        frame();
        // Check the actual sprite layer, including every bit after wrap.
        for (int row=0;row<44;++row) for (int x=0;x<48;++x) {
            int base[]={row*3,(row/2)*3,row ? 1+3*(row-1) : 0};
            int height[]={21,42,43};
            for (int n=0;n<3;++n) {
                int offset=(base[n]+x/16)&63;
                bool pixel=row<height[n] && (memory[0x3000+offset]&(128>>((x/2)&7)));
                assert(!!vic::completed()[dot(112+row,32+n*104+x)]==pixel);
            }
        }
    }
    puts("Crunch demo passed: normal, doubled and crunched data over eight frames");
}

static void lightPenTests() {
    for (int mode:{0,1,2}) {
        prepare();
        vic::mos6569r1=mode==1;
        vic::mos8565=mode==2;
        memory[0xdc01]=0;
        memory[0xd01a]=8;
        storeAt(100,24,0xdc03,16);
        assert(!(memory[0xd019]&8));
        cpu.emulate(3);
        assert(memory[0xd013]==(mode==2 ? 47 : 48) && memory[0xd014]==100);
        assert(vic::irqPending()==(mode!=1));
        memory[0xd019]=9;
        uint8_t readAck[]={0xad,0x19,0xd0,0xa2,8,0x8e,0x19,0xd0};
        cpu.pc=0x2000;
        memcpy(memory+cpu.pc,readAck,sizeof readAck);
        cpu.emulate(10);
        assert(cpu.a==0x89 && memory[0xd019]==1);
        vic::pen.aim=101*63+20;
        vic::pen.aimX=80;
        cpu.pc=0x2000;
        memset(memory+cpu.pc,0xea,128);
        cpu.emulate(100);
        assert(memory[0xd014]==100 && !vic::irqPending());
        vic::phase=vic::frameCycles-1;
        cpu.emulate(2);
        assert(memory[0xd013]==0xd1 && !memory[0xd014] && vic::irqPending());
    }
    prepare();
    // Joystick 1 fire shares PB4. An enabled pen interrupt must
    // dispatch via the actual RAM IRQ vector, even without raster IRQs.
    memory[0xd01a]=8;
    vic::phase=80*63+10;
    vic::hiddenRAM[0xfffe]=0;
    vic::hiddenRAM[0xffff]=0x30;
    joystick[1]=16;
    cpu.fInterruptDisable=false;
    cpu.emulate(9);
    assert(cpu.pc==0x3000 && memory[0xd014]==80);
    prepare();
    vic::phase=311*63+1;
    joystick[1]=16;
    cpu.emulate(2);
    assert(!(memory[0xd019]&8));
    prepare();
    vic::pen.aim=51*63+33; // during a bad-line stall
    vic::pen.aimX=82;
    cpu.emulate(52*63);
    assert(memory[0xd013]==82 && memory[0xd014]==51 && (memory[0xd019]&8));
    assert(!vic::irqPending());
#ifdef NTV64_NO_FIRMWARE
    puts("Light pen passed: PB4, revision IRQ, held input and bad line");
#else
    reset();
    assert(loadProgram("games/lightpen.prg"));
    for (int i=0;i<12;++i) completeFrame();
    auto field=[](int row,int col){return memory[1024+40*row+col];};
    assert(field(7,24)=='2' && field(7,25)=='8');
    assert(field(7,29)==(vic::mos6569r1 ? '0' : '8'));
    assert(field(9,20)==4 && field(9,21)=='1' && field(9,29)=='8');
    vic::pen.aim=151*63+35;
    vic::pen.aimX=92;
    completeFrame();
    completeFrame();
    assert(field(11,20)=='5' && field(11,21)==3);
    assert(field(11,24)=='9' && field(11,25)=='7');
    assert(field(11,29)==(vic::mos6569r1 ? '0' : '8'));
    puts("Light pen passed: PB4, revision IRQ, held input, bad line and hardware probe");
#endif
}

int main() {
    lightPenTests();
    reloadTests();
    revisionTests();
    halfClockTests();
    xTests();
    spriteFetchTests();
    borders();
    fetchTiming();
    colorBars();
    horizontalEffects();
#ifndef NTV64_NO_FIRMWARE
    demo();
#endif
    spriteTests();
    // Cycle numbers in VIC documentation start at one. A read at cycle 12
    // waits through cycle 54. A write at cycle 12 can still finish.
    assert(step(9,0xea)==2);
    assert(step(10,0xea)==45);
    assert(step(11,0xea)==45);
    assert(step(54,0xea)==2);
    assert(step(8,0x8d)==4); // STA ends with a write
    assert(cpu.emulate(1)==44); // next read has 42 cycles left to wait
    assert(step(7,0xee)==6); // INC ends with two writes
    assert(step(7,0xbd)==48); // LDA abs,X page crossing
    assert(step(9,0xd0)==46); // taken BNE, offset -1

    // A four-clock LDA finishing on the last cycle still sees the
    // old line, including the ninth raster bit at 255 -> 256.
    for (int offset:{59,60}) for (int reg:{0x11,0x12}) {
        prepare();
        vic::phase=255*63+offset;
        memory[0x2000]=0xad;
        memory[0x2001]=reg;
        memory[0x2002]=0xd0;
        assert(cpu.emulate(1)==4);
        assert(cpu.a==(reg==0x11 ? (offset==59 ? 0x1b:0x9b) : (offset==59 ? 255:0)));
    }

    // Sample the actual CIA timer register with a load straddling BA.
    prepare();
    cpu.emulate(50*63);
    vic::phase=51*63+8;
    memory[cpu.pc]=0xad;
    memory[cpu.pc+1]=4;
    memory[cpu.pc+2]=0xdc;
    cia::chips[0].timers[0].count=100;
    assert(cpu.emulate(1)==47);
    assert(cpu.a==53);

    for (int mode=0;mode<=8;++mode) {
        prepare();
        memory[0xd011]=mode==8 ? 0 : 16+mode;
        unsigned ticks=cpu.emulate(19656);
        unsigned lost=mode==8 ? 0 : 25*43;
        assert(ticks==19656+(lost&1));
        assert(2u*(cpu.pc-0x2000)+lost==ticks);
        assert(cia::chips[0].timers[0].count==65535-ticks);
    }
    prepare();
    memory[0xd011]=3;
    cpu.emulate(50*63);
    memory[0xd011]=0x1b; // too late for the enable latch
    assert(cpu.emulate(126)==126);
    assert(cpu.pc==0x2000+(52*63)/2);
    prepare();
    cpu.emulate(50*63);
    memory[0xd011]=3; // DEN was already seen at line 48
    memory[0xd012]=52;
    memory[0xd019]=0;
    memory[0xd01a]=1;
    assert(cpu.emulate(126)==127);
    assert(memory[0xd019]&1);
    assert(cpu.pc==0x2000+(52*63-42)/2);
    // Trigger one interrupt on a bad line and another on an ordinary line.
    // Verify the splits in the completed image, not just the IRQ latch.
    prepare();
    const uint8_t handler[]={
        0xee,0x21,0xd0,       // INC $d021
        0xa9,151,0x8d,0x12,0xd0, // LDA #151 / STA $d012
        0xa9,1,0x8d,0x19,0xd0,   // acknowledge raster IRQ
        0x40                     // RTI
    };
    memcpy(memory+0xc000,handler,sizeof handler);
    banking::ram(0xfffe)=0;
    banking::ram(0xffff)=0xc0;
    cpu.sp=0xff;
    cpu.fInterruptDisable=false;
    memory[0xd018]=0x12;
    memory[0xd016]=8;
    memory[0xd021]=2;
    memory[0xd012]=99;
    memory[0xd01a]=1;
    cpu.emulate(287*63);
    assert(cpu.sp==0xff && !(memory[0xd019]&1));
    const auto& image=vic::picture();
    for (int line=51;line<251;++line)
        assert(image[dot(line,160)]==(line<=99 ? 2 : line<151 ? 3 : 4));
    puts("Split screen passed: two raster handlers, 200 sampled rows");
    // STA $1800 must leave the serial port unchanged until cycle four.
    std::vector<uint8_t> blank(683*256);
    drive::mount(blank.data(),dos1541Rom);
    drive::processor.pc=0x200;
    drive::processor.a=8;
    drive::ram[0x200]=0x8d;
    drive::ram[0x201]=0;
    drive::ram[0x202]=0x18;
    drive::balance=4*985248-1;
    drive::catchUp();
    assert(!drive::serial.r[0] && drive::processor.pc==0x200);
    ++drive::balance;
    drive::catchUp();
    assert(drive::serial.r[0]==8 && drive::processor.pc==0x203 && !drive::balance);
    puts("PAL raster passed: all scroll offsets, DEN latch, reads, writes, IRQ and CIA time");
}
