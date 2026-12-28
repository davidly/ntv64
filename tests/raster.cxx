// Run the real CPU, CIA and VIC together, without the ROM's IRQ handler.
#define main console_main
#include "../ntv64.cxx"
#undef main
#include <cassert>

// reset() reads the C runtime environment. On Windows SDL_setenv can
// update a different runtime's environment than std::getenv reads.
static void selectVic(const char *model) {
#ifdef _WIN32
    int result=_putenv_s("NTV64_VIC",model);
#else
    int result=setenv("NTV64_VIC",model,1);
#endif
    assert(result==0);
}

static void prepare() {
    vic::capture=true;
    reset();
    vic::mos8565=vic::mos6569r1=false;
    banking::latch=0x35;
    banking::direction=0x2f;
    cpu.pc=0x2000;
    cpu.fInterruptDisable=true;
    memset(memory+cpu.pc,0xea,12000);
    memory[0xd011]=0x1b;
    cia::chips[0].timers[0].control=1;
    cia::chips[0].timers[0].stages=3;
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
    // Run through the wraparound DMA fetches before positioning a
    // later store. Jumping from clock zero skips slots 3 through 7.
    cpu.emulate(line*vic::lineCycles+(clock>=10 ? 9 : 0));
    vic::phase=line*vic::lineCycles+clock;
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
        assert(image[dot(100,x)]==(x<57 ? 2 : x<105 ? 5 : 7));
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

    // Clock 24 spans x=60..67. The old scroll must still launch
    // the glyph at x=60, then the new scroll restarts it at x=64.
    prepare();
    memory[0xd018]=0x12;
    memory[0xd016]=12;
    memset(memory+0x800,0x80,8);
    memset(memory+0xd800,1,1000);
    cpu.a=8;
    position(100,20);
    memory[cpu.pc]=0x8d;
    memory[cpu.pc+1]=0x16;
    memory[cpu.pc+2]=0xd0;
    completeFrame();
    for (int x=56;x<72;++x)
        assert(bool(vic::picture()[dot(100,x)]&vic::foreground)==(x==60 || x==64));

    // The upper border hides the picture but the collision latch still runs.
    prepare();
    memory[0xd018]=0x12;
    memory[0x7f8]=memory[0x7f9]=0x30;
    memset(memory+0xc00,0xff,3);
    memory[0xd000]=memory[0xd002]=80;
    spritesOn(3,12);
    cpu.emulate(15*63);
    assert(memory[0xd01e]==3);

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
    assert(memory[0xd019]&4); // Reading the collision does not clear its IRQ.
    memory[0xd01a]=4;
    assert(vic::irqPending());
    memory[0xd01a]=0;
    completeFrame();

    for (int x=56;x<80;++x)
        assert(vic::completed()[dot(100,x)]==(x<57 ? 6 : 8));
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
    assert(vic::phase==line*vic::lineCycles+clock);
}

// The first expanded line normally repeats. Clearing expansion in cycle
// 14 advances three bytes, cycle 15 crunches to one, and cycle 16 repeats.
static void spriteFetchTests() {
    for (int slot=0;slot<8;++slot) for (int clock=14;clock<=16;++clock) {
        prepare();
        memory[0xd018]=0x12;
        memory[0xd016]=8;
        memory[0xd000+2*slot]=80;
        memory[0xd017]=1<<slot;
        memory[0xd027+slot]=7;
        memory[0x7f8+slot]=0x30;
        memory[0xc00]=0x80;
        memory[0xc01]=0x40;
        memory[0xc03]=0x20;
        spritesOn(1<<slot,99);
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
        int pointer=i<3 ? 452+16*i : -4+16*(i-3);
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
            if (pointer<0) {
                // Start sprite 3 on the preceding row and carry its held pixel.
                vic::pipe.spriteTime=504+pointer;
                vic::paint(99,504);
            }
            vic::pipe.spriteTime=std::max(0,pointer);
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
    // Sprite 7 matches before its fetch, then moves to X=484.
    // A second match must shift the new data on the same raster line.
    prepare();
    auto& sh=vic::pipe.shift[7];
    sh.armed=true;
    sh.bits=0x800000;
    auto& row=vic::dma.lineData(100);
    row.visible=128;
    row.bytes[7][0]=0xc0;
    memory[0xd010]=128;
    memory[0xd00e]=414-256;
    vic::paint(100,11);
    assert(sh.index==2 && sh.remaining==23);
    memory[0xd00e]=484-256;
    vic::paint(100,81);
    assert(sh.index==2 && sh.remaining==23 && sh.bits==0x800000);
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
            assert(bg[dot(100,56)]==2);
            assert(bg[dot(100,57)]==(!modern && reg==0xd021 ? 5 : 2));
            assert(bg[dot(100,60)]==(reg==0xd020 ? 2 : modern ? 15 : 5));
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
                    assert(layer[dot(100,x)]==(x<62 ? 8 : 0));
                assert(memory[0xd01f]&1);
            } else if (reg==0xd027) {
                assert(layer[dot(100,56)]==(modern ? 16 : 8));
                assert(layer[dot(100,57)]==8);
            } else if (reg==0xd01c) {
                for (int x=56;x<80;++x)
                    assert(layer[dot(100,x)]==(x<(modern ? 62 : 64) ? 8 : 4));
            } else {
                assert(layer[dot(100,97)]==8 && !layer[dot(100,98)]);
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
    // The cycle 24 store takes effect at X=88. The old match at 87
    // survives, while the match at 88 uses the new position.
    for (int x:{87,88}) {
        start(x);
        storeAt(100,24,0xd000,160);
        completeFrame();
        assert(bool(vic::completed()[dot(100,63)])==(x==87));
        assert(bool(vic::completed()[dot(100,136)])==(x==88));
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
    start(85);
    memory[0xd01c]=memory[0xd01d]=1;
    memory[0xd025]=2;
    memory[0xd026]=4;
    memset(memory+0xc00,0x6c,3); // 01 10 11 00
    storeAt(100,24,0xd000,160);
    completeFrame();
    const int colors[]={3,8,5,0};
    for (int x=0;x<320;++x) {
        int expected=x>=61 && x<109 ? colors[((x-61)/4)%4] : 0;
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

// x64sc 3.9. A clock-32 store leaves column 16 intact, column 17
// sees the pin transition, and column 18 sees the final bank.
static void bankFetchTests() {
    const uint8_t patterns[]={0x11,0x3c,0x55,0xcc};
    const int port[4][4]={{0,1,2,3},{0,1,3,3},{0,3,2,3},{0,1,2,3}};
    const int ddr[4][4]={{0,1,2,3},{1,1,3,3},{2,3,2,3},{0,3,3,3}};
    for (auto model:{"6569","6567R8"}) {
        selectVic(model);
        for (bool direction:{false,true}) for (int from=0;from<4;++from)
        for (int to=0;to<4;++to) {
            prepare();
            memory[0xd011]=0x3b;
            memory[0xd016]=8;
            memory[0xd018]=0x18;
            // Keep the setup NOPs away from bank 0's bitmap at $2000.
            cpu.pc=0x2200;
            memory[0xdd00]=direction ? 0 : 3-from;
            memory[0xdd02]=direction ? from : 3;
            for (int bank=0;bank<4;++bank)
                for (int col=16;col<=18;++col)
                    banking::ram(bank*0x4000+0x2001+col*8)=patterns[bank];
            storeAt(52,32,direction ? 0xdd02 : 0xdd00,direction ? to : 3-to);
            int banks[]={from,direction ? ddr[from][to] : port[from][to],to};
            completeFrame();
            for (int x=0;x<24;++x)
                assert(bool(vic::picture()[dot(52,128+x)]&vic::foreground)==
                       bool(patterns[banks[x/8]] & (128>>(x%8))));
        }
        // The CPU writes in phase two, after the VIC fetched that
        // clock's byte. Cover both sides of the page boundary.
        for (int col:{8,15,24,31,32,36}) for (int offset=-1;offset<=1;++offset) {
            prepare();
            memory[0xdd02]=0;
            memory[0xd011]=0x3b;
            memory[0xd016]=8;
            memory[0xd018]=0x10;
            memory[col*8+1]=0;
            storeAt(52,col+16+offset,col*8+1,255);
            completeFrame();
            for (int x=0;x<8;++x)
                assert(bool(vic::picture()[dot(52,col*8+x)]&vic::foreground)==(offset<0));
        }
    }
    selectVic("6569");
    puts("PAL and NTSC CIA2 bank transitions and low RAM bitmap stores passed");
}

// x64sc 3.9, 6569 and 6567R8. A store can finish on the first
// BA warning clock. INC and DEC can finish one clock later because
// both final cycles are writes. Adjacent sprites share the warning.
static void spriteWriteTests() {
    unsigned checked=0;
    for (auto model:{"6569","6567R8"}) {
        selectVic(model);
        for (int slot=0;slot<8;++slot) for (bool adjacent:{false,true}) {
            unsigned mask=1<<slot;
            if (adjacent) mask|=1<<(slot ? slot-1 : 1);
            struct Write { int op,addr,value,first,second,third; };
            const Write writes[]={
                {0x8d,0x43f8+slot,0x81,0x55,0x55,0x55}, // STA pointer
                {0xee,0x43f8+slot,0x81,0x55,0x55,0x55}, // INC pointer
                {0x8d,0x6001,     0xff,0x18,0xff,0x7e}, // STA data
                {0xee,0x6000,     0x19,0x19,0x3c,0x7e}, // INC data
                {0x8d,0xdd00,     1,   0xcc,0xcc,0xcc}, // bank 2
                {0xce,0xdd00,     1,   0xcc,0xcc,0xcc}, // DEC bank port
                {0x8d,0xdd02,     0,   0x33,0x33,0x33}, // bank 0
                {0x8d,0xd018,     24,  0x55,0x55,0x55}  // screen at $4400
            };
            for (auto w:writes) for (int delta=-5;delta<=0;++delta) {
                prepare();
                memory[0xdd00]=2;
                memory[0xdd02]=3;
                memory[0xd018]=8;
                spritesOn(mask,60);
                memory[0x43f8+slot]=memory[0x83f8+slot]=memory[0x3f8+slot]=0x80;
                memory[0x47f8+slot]=0x81;
                const uint8_t original[]={0x18,0x3c,0x7e};
                memcpy(memory+0x6000,original,3);
                memset(memory+0x6040,0x55,3);
                memset(vic::hiddenRAM.data()+0xa000,0xcc,3);
                // The setup NOP stream runs at $2000. Move it out
                // of the way before testing bank 0 sprite bytes.
                cpu.pc=0x2200;
                memset(memory+0x2000,0x33,3);
                position(60,40);
                cpu.pc=0x2200;
                cpu.a=w.value;
                bool rmw=w.op!=0x8d;
                int delay=int(vic::spriteStart)+1+2*slot+delta-40-(rmw ? 6 : 4);
                auto code=memory+cpu.pc;
                if (delay&1) {
                    *code++=0x24; *code++=2; // BIT zp
                    delay-=3;
                }
                assert(delay>=0);
                code+=delay/2; // NOPs
                *code++=w.op; *code++=w.addr&255; *code++=w.addr>>8;
                cpu.emulate(45);
                // Even the stalled instruction must retire. A late
                // store changes RAM without changing the fetched row.
                assert(memory+cpu.pc>=code);
                int bits=w.addr==0xdd00 ? 3 : 255;
                assert((memory[w.addr]&bits)==w.value);
                bool early=delta<=(rmw ? -2 : -3)-(adjacent && slot ? 2 : 0);
                const uint8_t changed[]={uint8_t(w.first),uint8_t(w.second),uint8_t(w.third)};
                auto bytes=vic::dma.lineData(61).bytes[slot];
                assert(!memcmp(bytes,early ? changed : original,3));
                ++checked;
            }
        }
    }
    selectVic("6569");
    printf("%u PAL and NTSC sprite pointer, data and bank writes passed\n",checked);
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

static void extendedColor() {
    prepare();
    memory[0xd011]=0x5b;
    memory[0xd016]=8;
    memory[0xd018]=0x18; // $0400 screen, $2000 RAM font
    memory[0xdd02]=0;
    memory[0x21f8]=0x80;
    for (int group=0;group<4;++group) {
        memory[0xd021+group]=2+group;
        memory[0x400+group]=63+64*group;
        memory[0xd800+group]=13;
        assert(vic::background(8*group,0)==(vic::foreground|13));
        assert(vic::background(8*group+1,0)==2+group);
    }
    // A black pixel can still be foreground. In multicolor mode the
    // top bit of each pair controls both dots, except for low-ink text.
    for (int mode=1;mode<=3;++mode) {
        memory[0xd011]=mode&2 ? 0x7b : 0x5b;
        memory[0xd016]=mode&1 ? 24 : 8;
        for (int ink:{1,9}) {
            vic::Cell cell{255,uint8_t(ink)};
            for (int bit=0;bit<8;++bit) {
                bool paired=mode==3 || (mode==1 && ink==9);
                int flag=(0x96 & (128>>(paired ? bit&6 : bit))) ? vic::foreground : 0;
                assert(vic::decode(cell,0x96,bit)==flag);
            }
            // ECM clears A9 and A10 without losing the upper bitmap address.
            int addr=mode==1 ? 0x21f8 : 0x39f8;
            memory[addr]=0x96;
            assert(vic::graphicByte(cell,1023,0)==0x96);
        }
    }
    // Invalid text mode: the display is black, but an opaque sprite
    // behind the graphics still collides with each foreground pair.
    prepare();
    memory[0xd011]=0x5b;
    memory[0xd016]=24;
    memory[0xd018]=0x12;
    memory[0xd000]=80;
    memory[0xd01b]=1;
    memory[0xd027]=7;
    memory[0x7f8]=0x30;
    memset(memory+0xc00,255,63);
    memset(memory+0x800,0x99,8);
    memset(memory+0xd800,9,1000);
    spritesOn(1,99);
    completeFrame();
    for (int x=56;x<80;++x) {
        assert((vic::picture()[dot(100,x)]&15)==0);
        assert(vic::completed()[dot(100,x)]==((x&2) ? 8 : 0));
    }
    assert(memory[0xd01f]&1);
    puts("ECM passed: four backgrounds, graphics addresses, invalid mode priority and collisions");
}

static void dmaDelay() {
    // Start idle. Bring the next bad line forward from 52 to 51 by
    // overwriting YSCROLL at each possible clock around the fetch window.
    for (int clock=10;clock<=63;++clock) {
        prepare();
        memory[0xd011]=0x1c;
        memory[0xd018]=0x12;
        for (int i=0;i<40;++i) {
            memory[0x400+i]=i+1;
            memory[0xd800+i]=3;
        }
        storeAt(51,clock,0xd011,0x1b);
        // The next opcode (JMP) supplies $C on the otherwise floating
        // color bus. A read stalls until the end of cycle 54.
        assert(cpu.emulate(1)==unsigned(3+std::max(0,54-std::max(11,clock))));
        while (vic::phase<52*63) cpu.emulate(1);
        const auto& p=vic::pipe;
        int count=std::clamp(54-clock,0,40);
        int stray=std::clamp(clock-11,0,3);
        for (int i=0;i<40;++i) {
            assert(p.cells[i].code==(i>=count ? 0 : i<stray ? 255 : i+1));
            assert(p.cells[i].ink==(i>=count ? 0 : i<stray ? 12 : 3));
        }
        assert(p.display==(clock<63));
        assert(p.row==(clock<14 ? 1 : clock<58 ? 0 : 7));
        assert(p.base==(clock<14 ? 0 : count));
        while (vic::phase<53*63) cpu.emulate(1);
        if (clock>=58) assert(p.base==(clock==63 ? 0 : 40) && !p.display);
    }
    // Cancel a bad line before clock 14. The initial match already
    // switched to display state, so 40 graphics reads use stale cells.
    for (int clock=0;clock<=12;++clock) {
        prepare();
        memory[0xd018]=0x12;
        memory[0x400]=42;
        storeAt(50,63+clock,0xd011,0x1c);
        while (vic::phase<52*63) cpu.emulate(1);
        assert(vic::pipe.base==(clock ? 40 : 0));
        assert(!vic::pipe.display && vic::pipe.cells[0].code==0);
    }
    puts("DMA delay passed: 54 YSCROLL phases, CPU stalls, matrix addresses and bus colors");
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

    // The same hardware sprite crosses an open border and reappears
    // four times in the playfield. Compare the combined image with
    // x64sc 3.9 PAL 6569R3 over the common rows 16 through 286.
    for (int slot=4;slot<=7;++slot) for (int right=0;right<=1;++right) {
        char path[32];
        snprintf(path,sizeof path,"games/mux%d%d.prg",slot,right);
        reset();
        assert(loadProgram(path));
        for (int i=0;i<10;++i) frame();
        for (int i=0;i<8;++i) {
            frame();
            uint32_t hash=2166136261u;
            for (int pos=384;pos<384*272;++pos) {
                int bg=vic::picture()[pos], sprite=vic::completed()[pos];
                int color=sprite && !(bg&vic::border) ? sprite-1 : bg&15;
                hash=(hash^color)*16777619u;
            }
            assert(hash==(right ? 0xb73bbf1au : 0x55a92a0au));
        }
    }
    puts("Open border multiplexing passed for slots 4-7 on both sides");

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

    reset();
    assert(loadProgram("games/ecm.prg"));
    for (int i=0;i<8;++i) frame();
    for (int i=0;i<8;++i) {
        frame();
        for (int y=0;y<200;++y) for (int x=0;x<320;++x) {
            int code=memory[0x400+y/8*40+x/8];
            int colors[]={6,2,5,4};
            bool ink=chargenRom[8*(code&63)+y%8] & (128>>(x%8));
            int expected=(y>=51 && y<99) ? 0 : ink ? 1 : colors[x/80];
            assert((vic::picture()[dot(51+y,x)]&15)==expected);
        }
    }
    puts("ECM demo passed: 320 x 200 pixels, three invalid mode bands, eight frames");

    // FNV-1a over the 320x200 active palette indices, in raster order.
    // Reference captures: VICE 3.9 x64sc, PAL 6569R3, no filters.
    auto activeHash=[](bool composite=false,int margin=0) {
        uint64_t hash=14695981039346656037ULL;
        for (int y=51;y<251;++y) for (int x=-margin;x<320+margin;++x) {
            auto pos=dot(y,x);
            int bg=vic::picture()[pos],sprite=vic::completed()[pos];
            hash^=composite && sprite && !(bg&vic::border) ? sprite-1 : bg&15;
            hash*=1099511628211ULL;
        }
        return hash;
    };
    for (bool fli:{false,true}) {
        reset();
        assert(loadProgram(fli ? "games/fli.prg" : "games/vsp.prg"));
        for (int i=0;i<10;++i) frame();
        for (int i=0;i<8;++i) {
            frame();
            auto hash=activeHash();
            assert(hash==(fli ? 0x46e4edd0a73900d7ULL : 0x350d1cc7b59885d1ULL));
        }
    }
    puts("VSP and FLI passed: eight frames each matched the PAL reference");

    auto startProbe=[&](const char *path,bool modern=false) {
        // These probes need no ROM services. Enter at $C000 with
        // the KERNAL's VIC bank pins configured as outputs.
        prepare();
        vic::mos8565=modern;
        memory[0xdd02]=3;
        cpu.pc=0xc000;
        std::ifstream prg(path,std::ios::binary);
        assert(prg.get()==0 && prg.get()==0xc0);
        prg.read(reinterpret_cast<char*>(memory+cpu.pc),4096);
        assert(prg.gcount()==4096);
        for (int n=0;n<12;++n) frame();
    };
    FILE *manifest=fopen("games/rmw.txt","r");
    assert(manifest);
    char path[64];
    unsigned long long expected;
    int checked=0;
    while (fscanf(manifest,"%63s %llx",path,&expected)==2) {
        startProbe(path);
        auto hash=activeHash();
        if (hash!=expected) fprintf(stderr,"Frame mismatch in %s\n",path);
        assert(hash==expected);
        ++checked;
    }
    fclose(manifest);
    assert(checked==142);
    puts("D011 mode changes, FLD, INC/DEC and sprite DMA passed 142 PAL captures");

    manifest=fopen("games/modern.txt","r");
    assert(manifest);
    checked=0;
    while (fscanf(manifest,"%63s %llx",path,&expected)==2) {
        startProbe(path,true);
        if (activeHash()!=expected) fprintf(stderr,"8565 mismatch in %s\n",path);
        assert(activeHash()==expected);
        ++checked;
    }
    fclose(manifest);
    assert(checked==20);
    puts("20 PAL 8565 mode and scroll captures passed");

    unsigned differences=0;
    for (bool edges:{false,true}) {
        manifest=fopen(edges ? "games/edges.txt" : "games/collision.txt","r");
        assert(manifest);
        checked=0;
        while (fscanf(manifest,"%63s %llx",path,&expected)==2) {
            if (!edges) {
                unsigned second;
                assert(fscanf(manifest,"%u",&second)==1);
                if (second!=(expected&255)) ++differences;
                expected=(expected&0xff00)|second;
            }
            for (bool modern:{false,true}) {
                startProbe(path,modern);
                auto actual=edges ? activeHash(true,32) : (memory[0xc100]<<8)|memory[0xc101];
                if (actual!=expected)
                    fprintf(stderr,"Mismatch in %s on %d\n",path,modern ? 8565 : 6569);
                assert(actual==expected);
                if (!edges) assert(memory[0xc102]==6);
                ++checked;
            }
        }
        fclose(manifest);
        assert(checked==(edges ? 24 : 128));
    }
    assert(differences==16);
    puts("128 collision pairs passed (16 second reads per chip differ from x64sc), 24 borders passed");

    selectVic("6567R8");
    manifest=fopen("games/ntsc.txt","r");
    assert(manifest);
    checked=0;
    while (fscanf(manifest,"%63s %llx",path,&expected)==2) {
        startProbe(path);
        for (int i=0;i<3;++i) {
            if (activeHash(true,32)!=expected) {
                fprintf(stderr,"NTSC mismatch in %s, frame %d\n",path,12+i);
                assert(false);
            }
            if (i<2) frame();
        }
        ++checked;
    }
    fclose(manifest);
    assert(checked==511);
    selectVic("6569");
    puts("511 NTSC raster, sprite and bitmap probes matched x64sc for three frames each");

    manifest=fopen("games/sprites.txt","r");
    assert(manifest);
    checked=0;
    while (fscanf(manifest,"%63s %llx",path,&expected)==2) {
        for (bool modern:{false,true}) {
            startProbe(path,modern);
            if (activeHash(true)!=expected)
                fprintf(stderr,"Composite mismatch in %s on %d\n",path,modern ? 8565 : 6569);
            assert(activeHash(true)==expected);
            assert(memory[0xd01e]==3 && memory[0xd01f]==3);
            ++checked;
        }
    }
    fclose(manifest);
    assert(checked==80);
    puts("80 PAL composite frames and collision latches passed");
    manifest=fopen("games/scroll.txt","r");
    assert(manifest);
    checked=0;
    while (fscanf(manifest,"%63s",path)==1) {
        startProbe(path);
        for (int i=0;i<8;++i) {
            frame();
            assert(fscanf(manifest,"%llx",&expected)==1);
            auto hash=activeHash();
            if (hash!=expected) fprintf(stderr,"Frame %d mismatch in %s\n",i,path);
            assert(hash==expected);
            ++checked;
        }
    }
    fclose(manifest);
    assert(checked==64);
    puts("Bitmap fine scrolling matched 64 PAL frames");
}

static void lightPenTests() {
    // x64sc 3.9 PAL, synchronized PB4 probe with 0, 2, 12, 32, 34, 44
    // and 46 extra clocks. Raster Y and horizontal X wrap separately.
    struct Sample { unsigned clock, x, y; };
    const Sample samples[]={{30,0x46,40},{32,0x4e,40},{42,0x76,40},
                            {62,0xc6,40},{64,0xce,41},{74,0xf6,41},{76,2,41}};
    for (const auto& s:samples) for (int mode:{0,1,2}) {
        prepare();
        vic::mos6569r1=mode==1;
        vic::mos8565=mode==2;
        memory[0xdc01]=0;
        storeAt(40,s.clock,0xdc03,16);
        cpu.emulate(3);
        assert(memory[0xd013]==s.x-(mode==2) && memory[0xd014]==s.y);
        assert(bool(memory[0xd019]&8)==(mode!=1));
    }
    puts("PB4 passed: 21 PAL samples including raster and X wrap");
    for (int mode:{0,1,2}) {
        prepare();
        vic::mos6569r1=mode==1;
        vic::mos8565=mode==2;
        memory[0xdc01]=0;
        memory[0xd01a]=8;
        storeAt(100,24,0xdc03,16);
        assert(!(memory[0xd019]&8));
        cpu.emulate(3);
        assert(memory[0xd013]==(mode==2 ? 45 : 46) && memory[0xd014]==100);
        assert(vic::irqPending()==(mode!=1));
        memory[0xd019]=9;
        uint8_t readAck[]={0xad,0x19,0xd0,0xa2,8,0x8e,0x19,0xd0};
        cpu.pc=0x2000;
        memcpy(memory+cpu.pc,readAck,sizeof readAck);
        cpu.emulate(10);
        assert(cpu.a==0xf9 && memory[0xd019]==1);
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
    assert(field(7,20)=='4' && field(7,21)==(vic::mos8565 ? '5' : '6'));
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

static void unstableOpcodes() {
    // Run through the 6510 memory decoder, without DMA stalls. x64sc
    // 3.9 uses $EF for XAA in these cases. Keep ntv64's documented
    // $EE model, which also matches immediate LAX in both emulators.
    for (int op : {0x8b,0xab}) for (int a : {0,1,16,17,255})
        for (int x : {255,85}) for (int operand : {255,17,85}) {
            prepare();
            cpu.a=a;
            cpu.x=x;
            memory[0x2000]=op;
            memory[0x2001]=operand;
            assert(cpu.emulate(1)==2);
            int expected=(a|0xee)&operand&(op==0x8b ? x : 255);
            assert(cpu.a==expected && cpu.x==(op==0x8b ? x : expected));
            assert(cpu.fZero==(expected==0) && cpu.fNegative==bool(expected&128));
        }

    // AHX (both forms), TAS, SHY and SHX. On a page crossing the
    // masked value also drives the high byte of the write address.
    for (int op : {0x93,0x9b,0x9c,0x9e,0x9f})
        for (int low : {0,255}) for (int mask : {0xff,0x60,0x41}) {
            prepare();
            cpu.a=mask;
            cpu.x=op==0x9c ? 1 : mask;
            cpu.y=op==0x9c ? mask : 1;
            memory[0x2000]=op;
            memory[0x2001]=op==0x93 ? 2 : low;
            memory[2]=low;
            memory[3]=memory[0x2002]=0x60;
            int offset=(low+1)&255, value=mask&0x61;
            int target=low==255 ? value : 0x60;
            for (int page : {0x40,0x41,0x60,0x61}) memory[page*256+offset]=0;
            assert(cpu.emulate(1)==(op==0x93 ? 6 : 5));
            for (int page : {0x40,0x41,0x60,0x61})
                assert(memory[page*256+offset]==(page==target ? value : 0));
            if (op==0x9b) assert(cpu.sp==mask);
        }
    puts("Unstable opcodes passed 60 immediate and 30 store cases");
}

static void timerInterrupts() {
    // A CIA2 edge on cycle five redirects IRQ. On cycle six the
    // processor must execute the first instruction at the IRQ vector.
    bool previous=cia::original;
    for (unsigned count:{3u,4u}) {
        prepare();
        cia::original=true;
        cpu.fInterruptDisable=false;
        auto sp=cpu.sp;
        vic::hiddenRAM[0xfffa]=vic::hiddenRAM[0xfffe]=0;
        vic::hiddenRAM[0xfffb]=0x30;
        vic::hiddenRAM[0xffff]=0x40;
        memory[0x4000]=0xea;
        cia::chips[0].asserted=true;
        auto& chip=cia::chips[1];
        chip.write(13,129);
        chip.timers[0].control=9;
        chip.timers[0].stages=3;
        chip.timers[0].count=count;
        cpu.emulate(1);
        assert(cpu.sp==uint8_t(sp-3) && cpu.pc==(count==3 ? 0x3000 : 0x4000));
        if (count==4) {
            cpu.emulate(1);
            assert(cpu.pc==0x4001);
            cpu.emulate(1);
            assert(cpu.pc==0x3000 && cpu.sp==uint8_t(sp-6));
        }
    }
    cia::original=previous;
    // CIA2 NMI becomes visible on cycle three of a taken BNE. Only
    // the page-crossing branch polls again before the target opcode.
    bool saved=cia::original;
    for (bool cross : {false,true}) {
        prepare();
        cia::original=true;
        cpu.pc=cross ? 0x20fd : 0x2000;
        cpu.fZero=false;
        memory[cpu.pc]=0xd0;
        memory[cpu.pc+1]=2;
        vic::hiddenRAM[0xfffa]=0;
        vic::hiddenRAM[0xfffb]=0x30;
        auto& chip=cia::chips[1];
        chip.write(13,129);
        chip.timers[0].control=9;
        chip.timers[0].stages=3;
        chip.timers[0].count=1;
        cpu.emulate(1);
        assert(cpu.pc==(cross ? 0x2101 : 0x2004));
        if (!cross) {
            cpu.emulate(1);
            assert(cpu.pc==0x2005);
        }
        cpu.emulate(1);
        assert(cpu.pc==0x3000);
    }
    cia::original=saved;
    // x64sc PAL, CIA1 one-shot with force load. CLI followed by NOPs.
    // At IRQ entry the saved PC identifies the last completed NOP.
    for (int latch=6;latch<30;++latch) {
        prepare();
        cia::original=false; // The return addresses below use the shorter CIA delay.
        cia::chips[0]={};
        auto& chip=cia::chips[0];
        chip.write(4,latch);
        chip.write(5,0);
        chip.write(13,129);
        memory[0x2000]=0x58;
        cpu.sp=0xff;
        chip.write(14,25);
        for (int i=0;i<20 && cpu.sp==0xff;++i) cpu.emulate(1);
        assert(cpu.sp==0xfc && memory[0x1ff]==0x20);
        assert(memory[0x1fe]==1+(latch+3)/2);
        assert(chip.read(13)==129);
    }
}

// x64sc 3.9. A sprite at address zero colliding with a single dot
// at successive X positions revealed the two RAM bytes under the port.
// Store to DDR and data at the same clock on consecutive raster lines.
static void processorPortTests() {
    for (auto model:{"6569","6567R8"}) {
        selectVic(model);
        for (bool capture:{false,true}) for (bool bitmap:{false,true}) {
            int line=bitmap ? 52 : 246;
            for (int clock=bitmap ? 14 : 1;clock<=(bitmap ? 56 : int(vic::lineCycles));++clock) {
                prepare();
                vic::capture=capture;
                memory[0xdd00]=memory[0xdd02]=3;
                memory[0xd011]=bitmap ? 0x3b : 0;
                memory[0xd018]=0x18;
                for (int i=0;i<256;++i) {
                    memory[0x3f00+i]=memory[0x2000+i]=i;
                    memory[0x2100+i]=255-i;
                }
                const uint8_t pointers[]={0,48,36,52,68,84,100,116};
                memcpy(memory+0x7f8,pointers,8);
                cpu.pc=0x2200;
                if (bitmap) position(line-1,56);
                else vic::phase=(line-1)*vic::lineCycles+56;
                cpu.pc=0x2200;
                auto code=memory+cpu.pc;
                auto delay=[&](int n) {
                    if (n&1) { *code++=0x24; *code++=2; n-=3; }
                    code+=n/2;
                };
                delay(vic::lineCycles-56+clock-6);
                for (int a=0;a<2;++a) {
                    if (a) delay(vic::lineCycles-6);
                    *code++=0xa9; *code++=a ? 0x35 : 0x2f;
                    *code++=0x8d; *code++=a; *code++=0;
                }
                cpu.emulate(2*vic::lineCycles-56+clock);
                assert(memory+cpu.pc==code);
                assert(banking::peek(0)==0x2f && banking::peek(1)==0x35);
                for (int a=0;a<2;++a) {
                    int expected=255;
                    if (clock>=11 && clock<=15)
                        expected=(255-5*(line+a)-(clock-11))&255;
                    else if (bitmap && clock>=16 && clock<=55) {
                        int index=(clock-16)*8+1+a;
                        expected=index<256 ? index : 511-index;
                    } else {
                        int first=vic::ntsc ? 59 : 58;
                        int slot=(clock-first+int(vic::lineCycles))%int(vic::lineCycles);
                        if (slot<16 && !(slot&1)) expected=pointers[slot/2];
                    }
                    assert(memory[a]==expected);
                }
            }
        }
    }
    selectVic("6569");
    puts("6510 port and underlying RAM passed: PAL/NTSC pointer, refresh, idle and bitmap writes");
}

// x64sc 3.9: register mirrors, unused bits and 1024 consecutive
// LDA/STA/INX/BNE samples for each combination of mode and bus source.
static void vicBusTests() {
    prepare();
    for (int page=0;page<16;++page) for (int value:{0,0x5a,0xa5,255}) {
        for (int reg=0;reg<64;++reg) {
            if (reg!=0 && reg!=0x16 && reg!=0x18 && reg<0x20) continue;
            int mask=reg>=0x2f ? 255 : reg>=0x20 ? 240 : reg==0x16 ? 192 : reg==0x18 ? 1 : 0;
            cpu.pc=0x2000;
            cpu.a=value;
            int mirror=0xd000+64*page+reg;
            uint8_t code[]={0x8d,uint8_t(mirror),uint8_t(mirror>>8),0xad,uint8_t(reg),0xd0,
                            0xad,uint8_t(mirror),uint8_t(mirror>>8)};
            memcpy(memory+cpu.pc,code,sizeof code);
            cpu.emulate(1);
            for (int i=0;i<2;++i) {
                cpu.emulate(1);
                assert(cpu.a==(value|mask));
            }
        }
    }

    struct Trace { const char *model; uint8_t mode; uint32_t bus,color; };
    const Trace traces[]={
        {"6569",0x1b,0x00823741,0xb9e80a95},
        {"6569",0x3b,0xa975187d,0x13f969c5},
        {"6569",0x5b,0xb8ef66c3,0x7a4d19d5},
        {"6567R8",0x1b,0x58ded9af,0xc8ff73d5},
        {"6567R8",0x3b,0x4169b0af,0xfc96a355},
        {"6567R8",0x5b,0x9e1f08b5,0x9ee91d55},
    };
    for (auto t:traces) for (bool capture:{false,true})
    for (int addr:{0xde00,0xdf00,0xd800,0xdbff}) {
        selectVic(t.model);
        prepare();
        vic::capture=capture;
        memory[0xdd00]=memory[0xdd02]=3;
        memory[0xd011]=0;
        memory[0xd018]=0x18;
        memory[0xd800]=memory[0xdbff]=7;
        for (int i=0x400;i<0x800;++i) memory[i]=uint8_t(i^0x5a);
        for (int i=0x2000;i<0x4000;++i) memory[i]=uint8_t(i^((i>>8)*29));
        // Enter after the raster lock, enable display and wait for line 48.
        vic::phase=245*vic::lineCycles+24;
        cpu.pc=0xc000;
        uint8_t start[]={0xa9,t.mode,0x8d,0x11,0xd0,0xa9,48,0xcd,0x12,0xd0,0xd0,0xfb};
        memcpy(memory+cpu.pc,start,sizeof start);
        auto code=memory+cpu.pc+sizeof start;
        for (int page=0x40;page<=0x43;++page) {
            uint8_t loop[]={0xa2,0,0xad,uint8_t(addr),uint8_t(addr>>8),
                            0x9d,0,uint8_t(page),0xe8,0xd0,0xf7};
            memcpy(code,loop,sizeof loop);
            code+=sizeof loop;
        }
        auto end=uint16_t(code-memory);
        code[0]=0x4c; code[1]=uint8_t(end); code[2]=uint8_t(end>>8);
        cpu.emulate(24000);
        assert(cpu.pc==end);
        uint32_t h=2166136261u;
        for (int i=0x4000;i<0x4400;++i) h=(h^memory[i])*16777619u;
        assert(h==(addr>=0xde00 ? t.bus : t.color));
    }
    selectVic("6569");
    puts("VIC register mirrors and 49152 PAL/NTSC floating-bus and color RAM reads passed");
}

static void busReads() {
    prepare();
    // A pending IRQ lets the instruction after CLI complete, even when
    // that instruction sets I again. The stack contains the new status.
    cia::chips[0].asserted=true;
    memory[0x2000]=0x58;
    memory[0x2001]=0x78;
    cpu.sp=0xff;
    cpu.emulate(2);
    cpu.emulate(2);
    assert(cpu.pc==0x2002 && cpu.fInterruptDisable);
    cpu.emulate(7);
    assert(cpu.sp==0xfc && memory[0x1fe]==2 && (memory[0x1fd]&4));
    prepare();
    // Last driven upper port bits survive writes while configured as inputs.
    const uint8_t code[]={0xa9,0xff,0x85,0,0x85,1,0xa9,0,0x85,0,0x85,1,0xa5,1};
    memcpy(memory+cpu.pc,code,sizeof code);
    cpu.emulate(19);
    assert((cpu.a&0xc0)==0xc0);
    prepare();
    const uint8_t sid[]={0xa9,0xa5,0x8d,0x10,0xd4,0xad,0x3f,0xd4,0xad,0x19,0xd4,0xad,0x11,0xd4};
    memcpy(memory+cpu.pc,sid,sizeof sid);
    memory[0xd419]=0x42;
    cpu.emulate(10);
    assert(cpu.a==0xa5);
    cpu.emulate(8);
    assert(cpu.a==0x42);

    prepare();
    // Voice 3 starts at $55 and advances half a unit per clock. Both OSC3 reads occur
    // before the first audio sample. The unused register echoes OSC3.
    const uint8_t liveSid[]={
        0xa9,0x80,0x8d,0x0f,0xd4,0xa9,0x20,0x8d,0x12,0xd4,
        0xad,0x1b,0xd4,0xae,0x1f,0xd4,0xac,0x3b,0xd4
    };
    memcpy(memory+cpu.pc,liveSid,sizeof liveSid);
    cpu.emulate(24);
    assert(cpu.a==0x55+5 && cpu.x==0x55+5 && cpu.y==0x55+9);

    prepare();
    // The first, eleventh, sixteenth and fifty-sixth PAL cycles fetch
    // a sprite pointer, refresh data, an ECM idle byte and an idle byte.
    memory[0xd018]=0x10;
    memory[0xd011]=0x40;
    memory[0x7fb]=12;
    memory[0x3ffa]=34;
    memory[0x39ff]=56;
    memory[0x3fff]=78;
    vic::phase=63;
    assert(vic::floatingBus(1)==12);
    assert(vic::floatingBus(11)==34);
    assert(vic::floatingBus(16)==56);
    assert(vic::floatingBus(56)==78);

    // INC absolute,X reads the provisional address and then the
    // operand. On an original CIA, consecutive ICR reads can see
    // the source bit first and bit 7 alone on the next clock.
    bool saved=cia::original;
    prepare();
    cia::original=true;
    auto& chip=cia::chips[1];
    chip.write(13,129);
    chip.timers[0].control=9;
    chip.timers[0].stages=3;
    chip.timers[0].count=4;
    cpu.x=0;
    memory[0x2000]=0xfe;
    memory[0x2001]=0x0d;
    memory[0x2002]=0xdd;
    assert(cpu.emulate(1)==7);
    assert(chip.mask==1 && !chip.flags && !chip.edge);
    assert(cpu.fNegative && !cpu.fZero);
    cia::original=saved;

    for (int op:{0x91,0x99,0x9d}) {
        prepare();
        // STA $DCFD,index reads $DC0D before carrying into $DD0D.
        cpu.x=cpu.y=16;
        memory[0x2000]=op;
        memory[0x2001]=op==0x91 ? 2 : 0xfd;
        memory[2]=0xfd;
        memory[3]=memory[0x2002]=0xdc;
        cia::chips[0].flags=1;
        cia::chips[1].flags=2;
        cpu.a=0x81;
        assert(cpu.emulate(1)==(op==0x91 ? 6:5));
        assert(!cia::chips[0].flags && cia::chips[1].flags==2);
        assert(cia::chips[1].mask==1);
    }
}

// Split a line at every dot. A mid-cell write must see the same
// sequencer state as if every pixel had been decoded separately.
static void cellRendering() {
    prepare();
    memory[0xd021]=11;
    vic::Pipeline initial;
    initial.display=true;
    initial.vertical=false;
    initial.fetched=40;
    for (int i=0;i<40;++i) {
        initial.graphics[i]=uint8_t(i*37);
        initial.cells[i]={uint8_t(i*43),uint8_t(i%16)};
    }
    for (int mode:{0,32}) for (int scroll=0;scroll<16;++scroll) {
        memory[0xd011]=0x1b|mode;
        memory[0xd016]=scroll;
        for (int split=0;split<=vic::width;++split) {
            initial.skipped=split%4;
            auto fast=initial,slow=initial;
            std::array<uint8_t,vic::width> row;
            auto span=[&](int start,int end) {
                fast.render(100,row.data(),start,end);
                for (int x=start;x<end;++x)
                    assert(row[x]==slow.pixel(100,x-vic::left));
                assert(fast.bit==slow.bit && fast.current==slow.current);
                assert(fast.bitmapBackground==slow.bitmapBackground);
                assert(fast.closed==slow.closed && fast.vertical==slow.vertical);
            };
            span(0,split);
            memory[0xd016]^=7;
            span(split,vic::width);
            memory[0xd016]^=7;
        }
    }
    puts("VIC-II text and bitmap cells matched individual dots at every split");
}

// Compare the CPU's last bus cycle with x64sc across the frame boundary.
// The first clock retains the old line. The second exposes line zero,
// latches IRQ, and permits a write to acknowledge the new interrupt.
static void frameBoundaryTests() {
    for (auto model:{"6569","6567R8"}) {
        selectVic(model);
        for (int end=-4;end<=7;++end) for (int reg:{0x11,0x12,0x19,0x119}) {
            prepare();
            memory[0xd011]=memory[0xd012]=memory[0xd019]=0;
            memory[0xd01a]=1;
            vic::phase=vic::frameCycles-10+end;
            assert(cpu.emulate(6)==6); // three NOPs, possibly crossing the boundary
            cpu.a=1;
            memory[cpu.pc]=reg==0x119 ? 0x8d : 0xad;
            memory[cpu.pc+1]=uint8_t(reg);
            memory[cpu.pc+2]=0xd0;
            assert(cpu.emulate(4)==4);
            bool zero=end>=2;
            if (reg==0x11) assert(cpu.a==(zero ? 0 : 128));
            if (reg==0x12) assert(cpu.a==(zero ? 0 : uint8_t(vic::frameLines-1)));
            if (reg==0x19) assert(cpu.a==(zero ? 0xf1 : 0x70));
            if (reg==0x119) {
                memory[cpu.pc]=0xad;
                memory[cpu.pc+1]=0x19;
                memory[cpu.pc+2]=0xd0;
                cpu.emulate(4);
                assert(cpu.a==((end>=-2 && !zero) ? 0xf1 : 0x70));
            }
        }
    }
    selectVic("6569");
    puts("PAL and NTSC frame wrap passed: raster counter, IRQ and acknowledgement");
}

// x64sc 3.9: write on the last six clocks of row 245 or the first
// four of row 246, then read D019 with LDA absolute. The setup code
// acknowledges any earlier match before the timed store.
static void rasterWriteTests() {
    struct Trace { uint8_t reg,oldValue,newValue; const char *bits; };
    const Trace traces[]={
        {0x12,0,245,"1111100000"},   {0x12,0,246,"0011111111"},
        {0x12,246,0,"0000001111"},   {0x12,245,245,"0000000000"},
        {0x11,128,0,"1111100000"},   {0x11,0,128,"0000000000"},
        {0x12,245,246,"0011101111"}, {0x12,246,245,"1111101111"},
        {0x12,245,0,"0000000000"},   {0x12,0,244,"0000000000"},
        {0x11,128,128,"0000000000"}
    };
    for (auto model:{"6569","6567R8"}) {
        selectVic(model);
        // Masked IRQs must still latch with the CLI renderer off.
        for (bool capture:{false,true}) for (auto t:traces) for (int i=0;i<10;++i) {
            prepare();
            vic::capture=capture;
            memory[0xd011]=0;
            memory[0xd012]=245;
            memory[0xd000+t.reg]=t.oldValue;
            memory[0xd019]=memory[0xd01a]=0;
            vic::phase=246*vic::lineCycles+i-17;
            cpu.a=t.newValue;
            uint8_t code[]={0xea,0xea,0xea,0xea,0x8d,t.reg,0xd0,0xad,0x19,0xd0};
            memcpy(memory+cpu.pc,code,sizeof code);
            assert(cpu.emulate(16)==16);
            assert((cpu.a&1)==t.bits[i]-'0');
        }
        // A midline match cannot interrupt the STA that creates it.
        prepare();
        memory[0xd012]=memory[0xd019]=0;
        memory[0xd01a]=1;
        cpu.fInterruptDisable=false;
        vic::phase=40*vic::lineCycles+20;
        cpu.a=40;
        memory[cpu.pc]=0x8d;
        memory[cpu.pc+1]=0x12;
        memory[cpu.pc+2]=0xd0;
        assert(cpu.emulate(1)==4 && vic::irqPending());
        assert(cpu.emulate(1)==2);
        assert(cpu.emulate(1)==7);
    }
    selectVic("6569");
    puts("PAL and NTSC raster comparison writes and interrupt polling passed");
}

// x64sc 3.9, 6567R8. Start 24 clocks into line 245. Read D012
// every 14 CPU clocks so sprite stalls shift the observed raster.
// Y=0..6 matches at 256..262 before the frame counter wraps.
static void ntscWrapDMATests() {
    const int ys[]={245,250,255,0,1,5,6,7};
    struct Sweep { uint8_t mask,expand; uint32_t hashes[8]; };
    const Sweep cases[]={
        {1,0,{0x2a0294e9,0x146aaddc,0x344b8fd4,0xd37cbee3,0xa5aa0379,0x23ad861d,0x7a7a7112,0xbadb84aa}},
        {1,255,{0x5c4084d5,0xe955c853,0x70d3fd6b,0xa6e71447,0x64c1e4e7,0x359eb5f7,0x8292699d,0xeda90e4e}},
        {8,0,{0x2a0294e9,0x2d8a0e6b,0x344b8fd4,0xd37cbee3,0xa5aa0379,0x23ad861d,0x7a7a7112,0xbadb84aa}},
        {8,255,{0x5c4084d5,0x9501a81c,0x70d3fd6b,0xa6e71447,0x64c1e4e7,0x359eb5f7,0x8292699d,0xeda90e4e}},
        {128,0,{0x2c93780b,0xba1adf39,0x1a9646fe,0xc4fefc75,0xf09036fe,0x3056a5b1,0x21349f9f,0x592b8da2}},
        {128,255,{0x9c429e39,0x0a5bbbae,0xc429cda7,0x78020609,0x45ec29f6,0x9232d2a3,0xf2ea9a5e,0xf2df9872}},
        {255,0,{0xbd798e6a,0x1a9c3fde,0x119a4900,0x4a322160,0x26ecc8b2,0x5508057d,0x61be45b1,0x3f7f0395}},
        {255,255,{0x66dd7ebc,0x07546379,0x57363449,0x2aa07856,0x40f653d2,0xb7ca6c57,0x41c529a0,0xc976aa6c}},
    };
    for (auto& t:cases) for (int j=0;j<8;++j) {
        prepare();
        memory[0xd011]=memory[0xd015]=0;
        memory[0xd017]=t.expand;
        for (int i=0;i<8;++i) memory[0xd001+2*i]=ys[j];
        vic::phase=245*65+24;
        uint8_t loop[]={0xa9,t.mask,0x8d,0x15,0xd0,0xa2,0,
                        0xad,0x12,0xd0,0x9d,0,0x40,0xe8,0xd0,0xf7};
        memcpy(memory+cpu.pc,loop,sizeof loop);
        cpu.emulate(6000);
        uint32_t h=2166136261u;
        for (int i=0;i<256;++i) h=(h^memory[0x4000+i])*16777619u;
        assert(h==t.hashes[j]);
    }
    puts("NTSC frame wrap passed: 16384 raster reads with sprite DMA");
}

// x64sc 3.9. Two solid sprites first overlap on line 248. The IRQ
// handler saves the interrupted PC, VIC status, CIA status and sprite bits.
// Compare continuous execution with a host return after every instruction.
static void collisionIRQTests() {
    for (auto model:{"6567R8","6569"}) {
        selectVic(model);
        for (int sources:{1,4,5,8,9,12,13}) for (int timer:{155,160,165,170}) {
            if (!(sources&8) && timer!=160) continue;
            if (!strcmp(model,"6569") && sources!=4) continue;
            for (int dx=0;dx<64;++dx) for (bool single:{false,true}) {
                prepare();
                int x=(vic::ntsc ? 412 : 404)+dx;
                memory[0xd011]=memory[0xd015]=memory[0xd019]=memory[0xd01a]=0;
                memory[0xd012]=248;
                memory[0xd018]=0x14;
                memory[0xd010]=3;
                memory[0xd000]=memory[0xd002]=uint8_t(x);
                memory[0xd001]=memory[0xd003]=247;
                memory[0x7f8]=memory[0x7f9]=32;
                memset(memory+0x800,255,64);
                vic::hiddenRAM[0xfffe]=0;
                vic::hiddenRAM[0xffff]=0xc6;
                cia::chips[0]={};
                auto& cia1=cia::chips[0];
                cia1.write(4,timer);
                cia1.write(5,0);
                if (sources&8) cia1.write(13,129);
                vic::phase=245*vic::lineCycles+24;
                uint8_t start[]={0xa9,25,0x8d,14,0xdc,0xa9,3,0x8d,21,0xd0,
                                 0xa9,15,0x8d,25,0xd0,0xa9,uint8_t(sources&7),0x8d,26,0xd0,
                                 0x58,0x4c,0,0xc4};
                uint8_t handler[]={0xad,25,0xd0,0x8d,0,0x40,0xad,13,0xdc,0x8d,1,0x40,
                                   0xad,30,0xd0,0x8d,2,0x40,0x68,0x68,0x8d,3,0x40,
                                   0x68,0x8d,4,0x40,0x4c,27,0xc6};
                memcpy(memory+cpu.pc,start,sizeof start);
                memset(memory+0xc400,0xea,512);
                memcpy(memory+0xc600,handler,sizeof handler);
                for (int elapsed=0;elapsed<350;) elapsed+=cpu.emulate(single ? 1 : 350);
                // VICE return addresses in the NOP stream. The first
                // enabled source wins even when others latch during entry.
                int collision=(vic::ntsc ? 69 : 66)+(dx+12)/16;
                int pc=sources&4 ? collision : 255;
                if (sources&1) pc=std::min(pc,69);
                if (sources&8) pc=std::min(pc,timer<=160 ? 67 : timer==165 ? 70 : 72);
                assert(memory[0x4003]==pc && memory[0x4004]==0xc4);
                assert(memory[0x4002]==3);
                assert(memory[0x4001]==(sources&8 ? 129 : 1));
                if (dx<=40) assert(memory[0x4000]==(sources==8 ? 0x75 : 0xf5));
            }
        }
    }
    selectVic("6567R8");
    puts("PAL/NTSC collision IRQ timing and competing raster and CIA requests passed");
}

// Reprogram two active channels just before frame wrap. Hash 256
// paired D012/D01E reads against x64sc with and without Y expansion.
static void ntscReuseTests() {
    const int ys[]={2,3,6,7,23,24,25};
    struct Sweep { int a,b; uint8_t expand; uint32_t hashes[7]; };
    const Sweep cases[]={
        {0,1,0,{0xd0aaea67,0xb546aed9,0x59c0b0ff,0xa86cd8d6,0x86e759cb,0x54cf33d3,0xc7de93cc}},
        {0,1,255,{0xb546aed9,0xb546aed9,0xb546aed9,0xb546aed9,0xb546aed9,0x2bfc70b1,0x544f5843}},
        {2,3,0,{0x89233b7,0x20408a55,0x972eba1b,0xe549dfcd,0xd2adf8b2,0x989070fd,0x5967a276}},
        {2,3,255,{0x20408a55,0x20408a55,0x20408a55,0x20408a55,0x20408a55,0x43e4bf24,0x68c232df}},
        {3,7,0,{0x31884776,0x812ce7a8,0x6f94ed91,0x7c636014,0xf7b4890e,0x1e8eaa2,0xf8e81f47}},
        {3,7,255,{0x812ce7a8,0x812ce7a8,0x812ce7a8,0x812ce7a8,0x812ce7a8,0x21bb6019,0x3518106f}},
        {6,7,0,{0x85acfc34,0x261335e8,0xeb031e7f,0x6302e419,0x972d37be,0x3fb73701,0xe1d57027}},
        {6,7,255,{0x261335e8,0x261335e8,0x261335e8,0x261335e8,0x261335e8,0x4adccf9,0xdfc3898a}},
    };
    for (auto& t:cases) for (int j=0;j<7;++j) {
        prepare();
        memory[0xd011]=memory[0xd015]=memory[0xd010]=0;
        memory[0xd018]=20;
        memory[0xd017]=t.expand;
        memset(memory+0x800,255,64);
        for (int i:{t.a,t.b}) {
            memory[0xd000+2*i]=120;
            memory[0xd001+2*i]=245;
            memory[0x7f8+i]=32;
        }
        vic::phase=245*65+24;
        uint8_t mask=(1<<t.a)|(1<<t.b),y=ys[j];
        uint8_t enable[]={0xa9,mask,0x8d,21,0xd0};
        uint8_t loop[]={0xa9,y,0x8d,uint8_t(1+2*t.a),0xd0,0xa9,y,0x8d,uint8_t(1+2*t.b),0xd0,
                        0xa2,0,0xad,18,0xd0,0x9d,0,0x40,0xad,30,0xd0,0x9d,0,0x41,0xe8,0xd0,0xf1};
        memcpy(memory+cpu.pc,enable,sizeof enable);
        memcpy(memory+cpu.pc+sizeof enable+90,loop,sizeof loop);
        cpu.emulate(8000);
        uint32_t h=2166136261u;
        for (int i=0;i<512;++i) h=(h^memory[0x4000+i])*16777619u;
        assert(h==t.hashes[j]);
    }
    puts("NTSC sprite channel reuse across frame wrap passed");
}

static void ntscPenTests() {
    // x64sc 3.9 PB4 sweep, starting at clock 44 on line 40.
    for (unsigned end=44;end<109;++end) {
        prepare();
        memory[0xdc01]=0;
        vic::phase=40*65+end-4;
        memory[cpu.pc]=0x8d;
        memory[cpu.pc+1]=3;
        memory[cpu.pc+2]=0xdc;
        cpu.a=16;
        cpu.emulate(6);
        unsigned cycle=end%65;
        unsigned x=(206+4*cycle-(cycle>=62 ? 4 : 0))&255;
        assert(memory[0xd013]==x && memory[0xd014]==40+end/65 && (memory[0xd019]&8));
    }
    puts("NTSC light pen passed: all 65 clocks including repeated X positions");
}

static void ntscSpriteWrapTests() {
    // x64sc 3.9, NTSC 6567R8. Sweep one opaque pixel or pair through
    // X=256..511 against a solid sprite. Each sprite row lists half-open
    // collision ranges for each of the four anchors in that group.
    struct Ranges { int lo,hi,lo2=0,hi2=0; };
    struct Sweep {
        bool wide, multi, farBorder;
        Ranges hits[8][4];
    };
    const Sweep sweeps[]={
        {false,false,false,{
            {{362,363,375,389},{380,396},{388,404},{400,424}},
            {{365,379},{378,379,384,396},{384,404},{400,424}},
            {{365,389},{380,392},{388,392,399,404},{400,424}},
            {{365,389},{380,396},{388,403},{400,403,415,424}},
            {{365,389},{380,396},{388,404},{400,419}},
            {{365,389},{380,396},{388,404},{400,424}},
            {{365,389},{380,396},{388,404},{400,424}},
            {{365,389},{380,396},{388,404},{400,424}},
        }},
        {true,false,false,{
            {{361,363,375,405},{379,420},{387,428},{399,448}},
            {{364,379,384,405},{377,379,384,420},{384,428},{399,448}},
            {{364,392,399,405},{379,392,399,420},{387,392,399,428},{399,448}},
            {{364,403},{379,403,415,420},{387,403,415,428},{399,403,415,448}},
            {{364,405},{379,419},{387,419},{399,419,431,448}},
            {{364,405},{379,420},{387,428},{399,435,447,448}},
            {{364,405},{379,420},{387,428},{399,448}},
            {{364,405},{379,420},{387,428},{399,448}},
        }},
        {false,true,false,{
            {{361,363,375,389},{379,396},{387,404},{399,424}},
            {{364,379},{377,379,384,396},{384,404},{399,424}},
            {{364,389},{379,392},{387,392,399,404},{399,424}},
            {{364,389},{379,396},{387,403},{399,403,415,424}},
            {{364,389},{379,396},{387,404},{399,419}},
            {{364,389},{379,396},{387,404},{399,424}},
            {{364,389},{379,396},{387,404},{399,424}},
            {{364,389},{379,396},{387,404},{399,424}},
        }},
        {true,true,false,{
            {{359,363,375,405},{377,420},{385,428},{397,448}},
            {{362,379,384,405},{375,379,384,420},{384,428},{397,448}},
            {{362,392,399,405},{377,392,399,420},{385,392,399,428},{399,448}},
            {{362,403},{377,403,415,420},{385,403,415,428},{397,403,415,448}},
            {{362,405},{377,419},{385,419},{397,419,431,448}},
            {{362,405},{377,420},{385,428},{397,435,447,448}},
            {{362,405},{377,420},{385,428},{397,448}},
            {{362,405},{377,420},{385,428},{397,448}},
        }},
        {false,false,true,{
            {{410,434},{426,450},{442,466},{458,474}},
            {{410,434},{426,450},{442,466},{458,474}},
            {{410,434},{426,450},{442,466},{458,474}},
            {{415,434},{426,450},{442,466},{458,474}},
            {{410,419,431,434},{431,450},{442,466},{458,474}},
            {{410,434},{426,435,447,450},{447,466},{458,474}},
            {{410,434},{426,450},{442,451,463,466},{463,474}},
            {{410,434},{426,450},{442,458},{}},
        }},
        {false,true,true,{
            {{409,434},{425,450},{441,466},{457,474}},
            {{409,434},{425,450},{441,466},{457,474}},
            {{409,434},{425,450},{441,466},{457,474}},
            {{415,434},{425,450},{441,466},{457,474}},
            {{409,419,431,434},{431,450},{441,466},{457,474}},
            {{409,434},{425,435,447,450},{447,466},{457,474}},
            {{409,434},{425,450},{441,451,463,466},{463,474}},
            {{409,434},{425,450},{441,458},{}},
        }},
        {true,true,true,{
            {{407,458},{423,474},{439,474},{455,474}},
            {{407,458},{423,474},{439,474},{455,474}},
            {{407,458},{423,474},{439,474},{455,474}},
            {{415,458},{423,474},{439,474},{455,474}},
            {{407,419,431,458},{431,474},{439,474},{455,474}},
            {{407,435,447,458},{423,435,447,474},{447,474},{455,474}},
            {{407,451},{423,451,463,474},{439,451,463,474},{463,474}},
            {{407,458},{423,458},{439,458},{}},
        }},
    };
    const int anchors[][4]={{365,380,388,400},{410,426,442,458}};
    unsigned checked=0;
    for (auto& sweep:sweeps) for (int pattern=0;pattern<=(sweep.multi && !sweep.farBorder);++pattern)
    for (int i=0;i<8;++i) for (int j=0;j<4;++j) {
        // Both nonzero multicolor pairs must collide, including shared color 01.
        bool lowPair=pattern || (sweep.multi && sweep.farBorder);
        prepare();
        int other=i==7 ? 6 : 7;
        memory[0xd011]=0;
        memory[0xd018]=0x14;
        memory[0xd010]=255;
        memory[0xd01c]=sweep.multi ? 255 : 0;
        memory[0xd01d]=sweep.wide ? 255 : 0;
        memory[0xd015]=(1<<i)|(1<<other);
        memory[0xd001+2*i]=memory[0xd001+2*other]=40;
        memory[0xd000+2*other]=uint8_t(anchors[sweep.farBorder][j]);
        memory[0x7f8+i]=32;
        memory[0x7f8+other]=33;
        memset(memory+0x840,lowPair ? 0x55 : 255,64);
        for (int y=0;y<21;++y) memory[0x800+3*y]=lowPair ? 64 : 128;
        auto r=sweep.hits[i][j];
        for (int x=256;x<512;++x) {
            vic::phase=30*65;
            vic::dma={};
            vic::pipe={};
            cpu.pc=0x2000;
            memory[0xd000+2*i]=uint8_t(x);
            cpu.emulate(15*65);
            memory[0xd01e]=0; // discard startup and idle bus data
            cpu.emulate(7*65);
            bool hit=(x>=r.lo && x<r.hi) || (x>=r.lo2 && x<r.hi2);
            ++checked;
            assert(memory[0xd01e]==(hit ? memory[0xd015] : 0));
        }
    }
    assert(checked==73728);
    puts("NTSC sprite wrap passed: 73728 collision samples matched x64sc");
}

int main() {
    cellRendering();
    frameBoundaryTests();
    rasterWriteTests();
    processorPortTests();
    vicBusTests();
    busReads();
    unstableOpcodes();
    timerInterrupts();
    // End a NOP on either side of the IRQ poll, including frame wrap.
    for (unsigned row : {40u,0u}) for (unsigned age=0;age<=2;++age) {
        prepare();
        memory[0xd012]=row;
        memory[0xd019]=0;
        memory[0xd01a]=1;
        cpu.fInterruptDisable=false;
        vic::phase=(row ? row : 312)*63-2+age;
        if (age==2) {
            vic::phase-=2;
            assert(cpu.emulate(1)==2);
        }
        assert(cpu.emulate(1)==2);
        assert(vic::irqPending()==bool(row || age));
        if (age<(row ? 2u : 3u)) assert(cpu.emulate(1)==2);
        if (!row && !age) assert(cpu.emulate(1)==2);
        assert(cpu.emulate(1)==7);
    }
    dmaDelay();
    extendedColor();
    lightPenTests();
    reloadTests();
    revisionTests();
    halfClockTests();
    xTests();
    spriteFetchTests();
    borders();
    spriteWriteTests();
    bankFetchTests();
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
    // This drive used a private blank image. Disable it before the
    // next reset tries to remount the frontend's empty disk.
    drive::rom=nullptr;
    puts("PAL raster passed: all scroll offsets, DEN latch, reads, writes, IRQ and CIA time");

    selectVic("6567R8");
    collisionIRQTests();
    ntscReuseTests();
    ntscWrapDMATests();
    ntscPenTests();
    ntscSpriteWrapTests();
    for (unsigned i=0;i<8;++i) {
        for (unsigned extra=0;extra<=1;++extra) {
            prepare();
            assert(vic::ntsc && vic::frameCycles==17095 && vic::lineCycles==65);
            vic::phase=100*65;
            memory[0xd015]=1<<i;
            memory[0xd001+2*i]=100;
            assert(vic::busWait(0,55+2*i+extra,0)==extra*5);
        }
    }
    prepare();
    memory[0x2000]=0x4c;
    memory[0x2001]=0;
    memory[0x2002]=0x20;
    while (vic::frames<3) cpu.emulate(2000);
    assert(vic::frames==3);
    puts("NTSC raster passed: 65 clocks, 263 lines and eight sprite DMA windows");
}
