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
    vic::phase=0; // fixtures start at the first raster clock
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
static void resetBusTests() {
    reset();
    assert(vic::phase==7 && cia::mainsPhase==7*machine::mainsHz);
    drive::powerOn(dos1541Rom);
    auto& chip=drive::processor;
    drive::ram[0x100]=1;
    drive::ram[0x1ff]=2;
    drive::ram[0x1fe]=3;
    const uint8_t bus[]={0,0,1,2,3,dos1541Rom[0x3ffc],dos1541Rom[0x3ffd]};
    for (int i=0;i<7;++i) {
        drive::balance+=machine::clockHz-1;
        drive::catchUp();
        assert(drive::serial.timer[1]==uint16_t(-i));
        ++drive::balance;
        drive::catchUp();
        assert(!drive::balance && drive::dataBus==bus[i]);
        assert(drive::mechanism.timer[1]==uint16_t(-i-1));
        assert(chip.sp==uint8_t(-std::clamp(i-1,0,3)));
        if (i<6) assert(!chip.pc);
    }
    assert(chip.pc==(bus[5]|bus[6]<<8) && chip.fInterruptDisable);
    assert(drive::ram[0x100]==1 && drive::ram[0x1ff]==2 && drive::ram[0x1fe]==3);
    drive::rom=nullptr;
    puts("1541 reset bus and fractional drive clocks passed");
    assert(cpu.sp==0xfd && cpu.fInterruptDisable);
    assert(cpu.pc==(memory[0xfffc]|memory[0xfffd]<<8));

    // Reset takes priority over pending interrupts. The three stack
    // cycles read through S, including wraparound, without writing.
    for (int sp=0;sp<256;++sp) {
        prepare();
        for (int i=0;i<256;++i) memory[0x100+i]=uint8_t(i^sp);
        cpu.sp=uint8_t(sp);
        cpu.a=5; cpu.x=6; cpu.y=7;
        cpu.fDecimal=true;
        cpu.fInterruptDisable=false;
        cpu.useOldMask=cpu.polledIRQ=cpu.nmiPending=true;
        cart::nmiPending=cia::chips[1].edge=true;
        cia::chips[0].asserted=true;
        memory[0xd019]=memory[0xd01a]=1;
        // KERNAL was banked out. Releasing the CPU port restores it.
        memory[0xfffc]=0x34; memory[0xfffd]=0x12;
        vic::hiddenRAM[0xfffc]=0x78; vic::hiddenRAM[0xfffd]=0x56;
        memory[0x1234]=0xea;
        cpu.soft_reset();
        assert(cpu.emulate(1)==7 && cpu.pc==0x1234);
        assert(cpu.sp==uint8_t(sp-3) && cpu.fInterruptDisable && cpu.fDecimal);
        assert(cpu.a==5 && cpu.x==6 && cpu.y==7 && !banking::direction);
        for (int i=0;i<256;++i) assert(memory[0x100+i]==uint8_t(i^sp));
        assert(cpu.emulate(1)==2 && cpu.pc==0x1235);
    }
    // The reset reads can acknowledge an I/O register. DMA stalls
    // any of the seven clocks, including the three stack accesses.
    for (bool sprite:{false,true}) for (int dt=-7;dt<=0;++dt) {
        prepare();
        memory[0xd011]=24;
        memory[0xd015]=sprite;
        memory[0xd001]=47;
        unsigned edge=sprite ? 47*vic::lineCycles+vic::spriteStart-3 : 48*vic::lineCycles+11;
        vic::phase=edge+dt;
        cpu.pc=0xdc0d;
        cia::chips[0].flags=1;
        auto& timer=cia::chips[0].timers[0];
        timer.count=500;
        cpu.soft_reset();
        unsigned clocks=7+(dt==-7 ? 0 : sprite ? 5 : 43);
        assert(cpu.emulate(1)==clocks && !cia::chips[0].flags);
        assert(vic::phase==edge+dt+clocks && timer.count==500-clocks);
    }
    // The REU owns the bus until transfer completion. Keep the reset
    // request across short slices even when the interrupted CPU jammed.
    prepare();
    memory[cpu.pc]=2;
    cpu.emulate(1);
    assert(cpu.jammed);
    auto sp=cpu.sp;
    reu::reset(true);
    reu::write(2,0); reu::write(3,0x30);
    reu::write(7,3); reu::write(8,0);
    memory[0x3002]=0xa5;
    reu::write(1,0x90);
    cpu.soft_reset();
    assert(cpu.emulate(2)==2 && reu::active && cpu.sp==sp);
    assert(cpu.emulate(2)==8 && !reu::active && reu::ram[2]==0xa5);
    assert(!cpu.jammed && cpu.sp==uint8_t(sp-3));
    reu::reset(false);
    puts("Reset bus, stack wrap, interrupt priority, JAM and DMA passed");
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

static void vicMaskTests() {
    // x64sc 3.9, PAL 6569 and NTSC 6567R8. Final write from -6 to
    // +10 clocks relative to the raster match on line 246. Each entry
    // gives the stacked PC relative to the end of the instruction.
    constexpr int none=99;
    struct Probe { uint8_t op,reg,mask; int pc[17]; };
    const Probe probes[]={
        {0x8d,26,0,{4,4,3,3,2,2,1,1,1,1,1,1,1,1,1,1,1}}, // STA
        {0x8e,26,1,{none,none,none,none,none,none,none,none,0,0,0,0,-3,-3,-4,-4,-5}}, // STX
        {0x8d,25,1,{4,4,3,3,2,2,1,none,0,0,0,0,-3,-3,-4,-4,-5}},
        {0xee,26,0,{4,4,3,3,2,2,1,1,1,1,1,1,1,1,1,1,1}}, // INC
        {0xce,26,1,{none,none,none,none,none,none,none,none,0,0,0,0,0,0,-3,-3,-4}}, // DEC
        {0xee,25,1,{4,4,3,3,2,2,1,none,0,0,0,0,0,0,-3,-3,-4}},
        {0x0e,25,1,{4,4,3,3,2,2,1,1,0,0,0,0,0,0,-3,-3,-4}} // ASL
    };
    for (auto& p:probes) for (int t=-6;t<=10;++t) for (bool sliced:{false,true}) {
        prepare();
        cia::chips[0]={};
        memory[0xd011]=memory[0xd019]=0;
        memory[0xd012]=246;
        memory[0xd01a]=p.mask;
        vic::hiddenRAM[0xfffe]=0;
        vic::hiddenRAM[0xffff]=0x30;
        cpu.sp=255;
        cpu.a=1;
        cpu.x=0;
        cpu.fInterruptDisable=false;
        vic::phase=246*vic::lineCycles+t-20-((p.op==0x8d || p.op==0x8e) ? 4 : 6);
        const uint8_t code[]={p.op,p.reg,0xd0};
        memcpy(memory+0x200a,code,sizeof code);
        for (unsigned elapsed=0;elapsed<50;) elapsed+=cpu.emulate(sliced ? 1 : 50);
        int pc=p.pc[t+6];
        assert(cpu.sp==(pc==none ? 255 : 252));
        if (pc==none) continue;
        assert(memory[0x1ff]==0x20 && memory[0x1fe]==13+pc);
        // A sampled interrupt survives clearing the flag or mask.
        // ASL at +2 reads before the match and writes zero to bit 0 twice.
        unsigned status=pc || (p.op==0x0e && t==2) ? 0x81 : p.reg==25 ? 0 : 1;
        assert(((memory[0xd019]&1)|(vic::irqPending() ? 128 : 0))==status);
    }
}

static void penFrameTests() {
    // x64sc 3.9, 6569 and 6567R8. End STA DDRB at offset t from
    // line zero. Optionally release PB4 six clocks later.
    for (int t=-12;t<=2;++t) for (bool release:{false,true})
    for (bool prior:{false,true}) for (bool sliced:{false,true}) {
        prepare();
        memory[0xdc01]=memory[0xdc03]=0;
        vic::pen.latched=prior;
        memory[0xd013]=prior ? 0x46 : 0;
        memory[0xd014]=prior ? 245 : 0;
        vic::phase=vic::frameCycles+t-6;
        const uint8_t code[]={
            0xa9,16,0x8d,3,0xdc,0xa9,uint8_t(release ? 0 : 16),0x8d,3,0xdc,
            0xad,0x13,0xd0,0x8d,0,0x40,0xad,0x14,0xd0,0x8d,1,0x40,
            0xad,0x19,0xd0,0x8d,2,0x40,0xa9,8,0x8d,0x19,0xd0
        };
        memcpy(memory+cpu.pc,code,sizeof code);
        for (unsigned elapsed=0;elapsed<60;) elapsed+=cpu.emulate(sliced ? 1 : 60);
        bool fired=!release || t>=-4;
        unsigned x=(vic::ntsc ? 0xd5 : 0xd1)+(t==2);
        unsigned oldX=prior ? 0x46 : 0;
        assert(memory[0x4000]==(fired && t>=-8 ? x : oldX));
        assert(memory[0x4001]==(prior && !fired ? 245 : 0));
        assert(bool(memory[0x4002]&8)==fired);
        assert(memory[0xd013]==(fired ? x : oldX) && !(memory[0xd019]&8));
    }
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
        cpu.emulate(4);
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
    for (int state=0;state<4;++state)
    for (int mode:{0,32}) for (int scroll=0;scroll<16;++scroll) {
        initial.vertical=state&1;
        initial.display=!(state&2);
        initial.closed=true;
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

// x64sc 3.9. CIA1 SDR supplies BRK at DC0C and ICR at DC0D
// records whether a discarded read saw timer B. Vary the JMP timing
// relative to BA, then move an NMI through BRK or IRQ entry.
static void interruptBusTests() {
    enum { Brk, IRQ, IRQatICR, NMI, NMIatICR, BrkNMI, IRQNMI };
    const int expirations[]={-10,0,1,2};
    for (bool sprite:{false,true}) for (int mode=Brk;mode<=IRQNMI;++mode) {
        bool redirect=mode>=BrkNMI;
        bool nmi=mode>=NMI;
        bool cli=mode==IRQ || mode==IRQatICR || mode==IRQNMI;
        bool atICR=mode==IRQatICR || mode==NMIatICR;
        int edge=sprite ? vic::lineCycles+(vic::ntsc ? 55 : 54) : 2*vic::lineCycles+11;
        for (int dt=-7;dt<=2;++dt) for (int j=0;j<(redirect ? 12 : 4);++j)
        for (bool single:{false,true}) {
            prepare();
            memory[0xd011]=memory[0xd015]=memory[0xd019]=memory[0xd01a]=0;
            memory[0xd001]=47;
            vic::hiddenRAM[0xfffa]=vic::hiddenRAM[0xfffe]=0;
            vic::hiddenRAM[0xfffb]=0xc7;
            vic::hiddenRAM[0xffff]=0xc6;
            cia::chips[0]=cia::chips[1]={};
            auto& timer=cia::chips[nmi];
            int adj=redirect ? j-1 : expirations[j];
            timer.write(4,edge+dt-34+(redirect ? adj : 0));
            timer.write(5,0);
            if (mode!=Brk) timer.write(13,129);
            cia::chips[0].write(6,redirect ? 5 : edge+dt-38+adj);
            cia::chips[0].write(7,0);
            if (mode==IRQNMI) cia::chips[0].write(13,130);
            vic::phase=46*vic::lineCycles+24;
            const uint8_t start[]={0xa9,25,0x8d,14,uint8_t(nmi ? 0xdd : 0xdc),
                0xa9,25,0x8d,15,0xdc,0xa9,uint8_t(sprite),0x8d,21,0xd0,0xa9,24,0x8d,17,0xd0};
            auto* p=memory+cpu.pc;
            memcpy(p,start,sizeof start);
            p+=sizeof start;
            int delay=edge+dt-24-24-5;
            if (delay&1) { *p++=0x24; *p++=2; delay-=3; }
            p+=delay/2;
            *p++=cli ? 0x58 : 0xea;
            *p++=0x4c; *p++=atICR ? 13 : 12; *p++=0xdc;
            for (uint8_t page:{0xc6,0xc7}) {
                // Read ICR first, then save B/I, return PC and handler page.
                const uint8_t handler[]={0xad,13,0xdc,0x29,2,0x8d,0,0x40,
                    0x68,0x29,20,0x8d,1,0x40,0x68,0x8d,2,0x40,0x68,0x8d,3,0x40,
                    0xa9,page,0x8d,4,0x40,0x4c,27,page};
                memcpy(memory+(page<<8),handler,sizeof handler);
            }
            for (unsigned elapsed=0;elapsed<300;) elapsed+=cpu.emulate(single ? 1 : 300);
            // A late NMI stacks C603 after the IRQ handler's first LDA.
            // An earlier one can preempt BRK or redirect its vector only.
            bool nested=redirect && dt<=-2 && adj>5;
            bool first=mode==BrkNMI && adj<=(dt<=0 ? 0 : sprite ? 5 : 43);
            bool brk=mode==Brk || (mode==BrkNMI && !first && !nested);
            bool pending=redirect ? !nested && !brk :
                         (mode==IRQ || mode==NMI || (adj==2 && dt<=-2));
            assert(memory[0x4000]==(pending ? 2 : 0));
            assert(memory[0x4001]==(brk ? 20 : cli && !nested ? 0 : 4));
            assert(memory[0x4002]==(nested ? 3 : brk ? 14 : atICR ? 13 : 12));
            assert(memory[0x4003]==(nested ? 0xc6 : 0xdc));
            assert(memory[0x4004]==(nmi ? 0xc7 : 0xc6));
        }
    }
    puts("BRK, IRQ and NMI discarded reads and vector selection during DMA passed");
}

// x64sc 3.9. Execute a stack opcode from CIA1 SDR so its next
// byte is ICR. A second RTS case reads ICR via the saved PC instead.
// For JSR, DDRB supplies the opcode and timer A supplies the address.
static void stackBusTests() {
    for (bool sprite:{false,true}) for (int op:{0x08,0x28,0x48,0x68,0x40,0x60,0x20,0x160}) {
        bool jsr=op==0x20, returnICR=op==0x160;
        int edge=sprite ? vic::lineCycles+(vic::ntsc ? 55 : 54) : 2*vic::lineCycles+11;
        for (int dt=jsr ? -9 : -6;dt<=(jsr ? 4 : 2);++dt) {
            prepare();
            memory[0xd011]=24;
            memory[0xd015]=sprite;
            memory[0xd001]=47;
            vic::phase=46*vic::lineCycles+30;
            auto& chip=cia::chips[0];
            chip={};
            chip.write(4,255);
            chip.write(5,jsr ? 0x50 : 0);
            chip.write(14,17);
            chip.write(12,uint8_t(op));
            chip.flags=2;
            memory[0xdc03]=jsr ? 0x20 : 0;
            cpu.sp=jsr ? 0xfd : 0xfc;
            memory[0x1fd]=returnICR ? 13 : op==0x60 ? 0xff : 0x24;
            memory[0x1fe]=returnICR ? 0xdc : op==0x60 ? 0xc4 : 0;
            memory[0x1ff]=0xc5;
            memory[0xc400]=0x60;
            int pos=returnICR ? 0xc400 : jsr ? 0xdc03 : 0xdc0c;
            int delay=edge+dt-30-3;
            auto* p=memory+cpu.pc;
            if (delay&1) { *p++=0x24; *p++=2; delay-=3; }
            p+=delay/2;
            *p++=0x4c; *p++=uint8_t(pos); *p++=uint8_t(pos>>8);
            // DMA may stall the JMP itself. Stop at the opcode boundary.
            while (cpu.pc>=0x2000 && cpu.pc<0x2100) cpu.emulate(1);
            assert(cpu.pc==pos);
            cpu.emulate(1);
            if (jsr) {
                // BA shifts the low operand fetch only if it hasn't
                // completed by the first warning clock.
                int low=(sprite ? (vic::ntsc ? 166 : 169) : (vic::ntsc ? 145 : 149))-dt;
                if (dt>=-1) low-=sprite ? 5 : 43;
                assert(cpu.pc==0x5000+low && cpu.sp==0xfb);
                assert(memory[0x1fd]==0xdc && memory[0x1fc]==5);
                continue;
            }
            bool push=op==8 || op==0x48, pull=op==0x28 || op==0x68;
            assert(cpu.pc==(returnICR ? 0xdc0e : push || pull ? 0xdc0d : 0xc500));
            assert(cpu.sp==(push ? 0xfb : pull ? 0xfd : op==0x40 ? 0xff : 0xfe));
            assert(!(chip.flags&2));
            // The monitor resumes with LDA DC04. A push can complete
            // during BA warning, saving a clock at offset -2.
            cpu.pc=0xc700;
            memory[0xc700]=0xad; memory[0xc701]=4; memory[0xc702]=0xdc;
            cpu.emulate(1);
            int count=sprite ? (vic::ntsc ? 153 : 156) : (vic::ntsc ? 94 : 98);
            assert(cpu.a==count-dt+(push ? 3+(dt==-2) : pull ? 2 : 0));
        }
    }
    puts("Stack dummy reads, RTS return fetch and JSR operand timing passed");
}

// x64sc 3.9. Stop before fetching the target opcode to distinguish
// the branch's discarded reads from the next instruction's fetch.
static void branchIOTests() {
    // BPL ($10) comes from the TOD hour or the low byte of timer A.
    // The offset comes from SDR or the high byte of the stopped timer.
    struct CIAProbe { int pos,offset; bool clears; };
    const CIAProbe cases[]={
        {0x4b,4,true}, {0xfb,4,true},       // fall-through reads ICR
        {0xf4,23,true}, {0xf4,22,false},    // forward carry to $0D or $0C
        {0x04,-9,true}, {0x04,-10,false}    // backward carry to $FD or $FC
    };
    for (int id:{0,1}) for (auto t:cases) for (bool taken:{false,true}) {
        prepare();
        auto& chip=cia::chips[id];
        chip={};
        chip.flags=2;
        chip.write(11,0x10);
        chip.write(12,uint8_t(t.offset));
        chip.timers[0].count=0x10|(uint8_t(t.offset)<<8);
        cpu.pc=0xdc00+256*id+t.pos;
        cpu.fNegative=!taken;
        int next=cpu.pc+2, target=next+(taken ? t.offset : 0);
        assert(cpu.emulate(1)==unsigned(2+taken+((next>>8)!=(target>>8))));
        assert(cpu.pc==target && chip.flags==(taken && t.clears ? 0 : 2));
    }
    // A VIC register mirror supplies each instruction. Reading D01E
    // clears the collision bits but leaves the interrupt flag latched.
    // In the last case D01E supplies the offset even for untaken BPL.
    struct VICProbe { int pos,offset; bool clears; };
    const VICProbe vicCases[]={{0xd01c,4,true},{0xd0dc,48,true},{0xd0d0,76,true},
                               {0xd0d0,75,false},{0xd01d,3,true}};
    for (auto t:vicCases) for (bool taken:{false,true}) {
        prepare();
        cpu.pc=t.pos;
        cpu.fNegative=!taken;
        memory[t.pos&0xd03f]=0x10;
        memory[(t.pos+1)&0xd03f]=t.offset;
        memory[0xd01e]=3;
        memory[0xd019]=4;
        cpu.emulate(1);
        assert(cpu.pc==t.pos+2+(taken ? t.offset : 0));
        assert(memory[0xd01e]==((taken || t.pos==0xd01d) && t.clears ? 0 : 3));
        assert(memory[0xd019]&4);
    }
    puts("CIA and VIC branch operand and dummy reads passed");
}

// x64sc 3.9. FNV-1a over the stacked I bit and return PC (low, high).
// BVC stays on the page, crosses forward or crosses backward. BVS
// falls through. The timer sweeps vary both branch and underflow time.
static void branchPollTests() {
    enum { TimerIRQ, TimerNMI, RasterIRQ };
    struct Sweep { int clocks,source; uint8_t sprites; uint32_t hashes[4]; };
    const Sweep sweeps[]={
        {63,0,  0,{0x8cc08c7bu,0x63c1b102u,0x2c819202u,0x6d5a906eu}},
        {63,0,  1,{0x69af6e4fu,0x3bffcadau,0xbba72aaau,0x640625b6u}},
        {63,1,  0,{0x8cc08c7bu,0x63c1b102u,0x2c819202u,0x6d5a906eu}},
        {63,1,  1,{0x69af6e4fu,0x3bffcadau,0xbba72aaau,0x640625b6u}},
        {63,2,  0,{0x54b460d0u,0x28b70e3du,0x38dab5bfu,0x918bbaa3u}},
        {63,2,  4,{0x54b460d0u,0x28b70e3du,0x38dab5bfu,0x918bbaa3u}},
        {63,2,  8,{0xa0a3ab87u,0x73cba317u,0xb241b4d9u,0x44025285u}},
        {63,2, 16,{0xa0a3ab87u,0x73cba317u,0xb241b4d9u,0x44025285u}},
        {63,2,255,{0xa0a3ab87u,0x73cba317u,0xb241b4d9u,0x44025285u}},
        {65,0,  0,{0x9ec560cfu,0x6116d9f2u,0xc65dc1cau,0x9423936eu}},
        {65,0,  1,{0x33bbb9f8u,0x063a685du,0x341e8cedu,0x9f74fcf9u}},
        {65,1,  0,{0x9ec560cfu,0x6116d9f2u,0xc65dc1cau,0x9423936eu}},
        {65,1,  1,{0x33bbb9f8u,0x063a685du,0x341e8cedu,0x9f74fcf9u}},
        {65,2,  0,{0x54b460d0u,0x28b70e3du,0x38dab5bfu,0x918bbaa3u}},
        {65,2,  4,{0x6414e14cu,0xb3eeb2f7u,0xb09e158du,0xf2e9b585u}},
        {65,2,  8,{0xa0a3ab87u,0x73cba317u,0xb241b4d9u,0x44025285u}},
        {65,2, 16,{0xa0a3ab87u,0x73cba317u,0xb241b4d9u,0x44025285u}},
        {65,2,255,{0xa0a3ab87u,0x73cba317u,0xb241b4d9u,0x44025285u}},
    };
    const int positions[]={0xc440,0xc4f0,0xc510,0xc440};
    const int offsets[]={-3,-1,0,1,3};
    for (const auto& s:sweeps) {
        if (s.clocks!=int(vic::lineCycles)) continue;
        bool raster=s.source==RasterIRQ;
        int edge=2*s.clocks+(raster ? 0 : 11);
        if (s.sprites) {
            edge=s.clocks+(vic::ntsc ? 55 : 54);
            for (int mask=s.sprites;!(mask&1);mask>>=1) edge+=2;
        }
        for (int m=0;m<4;++m) for (bool single:{false,true}) {
            uint32_t hash=2166136261u;
            for (int dt=-7;dt<=2;++dt) for (int j=0;j<(raster ? 1 : 5);++j) {
                prepare();
                memory[0xd011]=memory[0xd015]=memory[0xd019]=memory[0xd01a]=0;
                memory[0xd012]=48;
                for (int i=0;i<8;++i) memory[0xd001+2*i]=47;
                vic::hiddenRAM[0xfffa]=vic::hiddenRAM[0xfffe]=0;
                vic::hiddenRAM[0xfffb]=vic::hiddenRAM[0xffff]=0xc6;
                cia::chips[0]=cia::chips[1]={};
                bool nmi=s.source==TimerNMI;
                auto& timer=cia::chips[nmi];
                timer.write(4,edge-33+(raster ? 0 : offsets[j]));
                timer.write(5,0);
                if (!raster) timer.write(13,129);
                vic::phase=46*s.clocks+24;
                // Match the probe's PC even if an interrupt beats the JMP.
                cpu.pc=0xc079;
                memset(memory+cpu.pc,0xea,0xc600-cpu.pc);
                auto* p=memory+cpu.pc;
                auto store=[&](uint8_t value,int addr) {
                    *p++=0xa9; *p++=value; *p++=0x8d;
                    *p++=uint8_t(addr); *p++=uint8_t(addr>>8);
                };
                store(25,nmi ? 0xdd0e : 0xdc0e);
                store(s.sprites,0xd015);
                store(24,0xd011);
                store(1,0xd019);
                store(raster,0xd01a);
                *p++=0xb8; *p++=0x58; // CLV, CLI
                int delay=edge+dt-24-34-3;
                if (delay&1) { *p++=0x24; *p++=2; delay-=3; }
                p+=delay/2;
                int pos=positions[m];
                *p++=0x4c; *p++=uint8_t(pos); *p++=uint8_t(pos>>8);
                memory[pos]=m==3 ? 0x70 : 0x50;
                memory[pos+1]=m==2 ? 0xc0 : 0x20;
                const uint8_t handler[]={0x68,0x29,4,0x8d,0,0x40,0x68,0x8d,1,0x40,
                                         0x68,0x8d,2,0x40,0x4c,14,0xc6};
                memcpy(memory+0xc600,handler,sizeof handler);
                memset(memory+0x4000,0,3);
                for (unsigned elapsed=0;elapsed<300;) elapsed+=cpu.emulate(single ? 1 : 300);
                for (int k=0;k<3;++k) hash=(hash^memory[0x4000+k])*16777619u;
            }
            assert(hash==s.hashes[m]);
        }
    }
    puts("Branch IRQ and NMI timing across pages and DMA stalls passed");
}

// x64sc 3.9. Hash the stacked I bit and return PC (low, high), or
// three zero bytes when masked. Columns: SEI, PLP clearing/setting I,
// RTI clearing/setting I. RTI returns to C500 instead of the C400 stream.
static void maskPollTests() {
    struct Sweep { int clocks; bool raster; uint8_t sprites; uint32_t hashes[5]; };
    const Sweep sweeps[]={
        {63,0,  0,{0x13da8e0fu,0x551305a2u,0x4413adeeu,0x6cdb01c6u,0x75be6439u}},
        {63,0,  1,{0xcb26d3ddu,0x551305a2u,0xf6f5a548u,0x6cdb01c6u,0x606efc2fu}},
        {63,1,  0,{0x3080331du,0xa254a959u,0x3f382833u,0x5a1ccd2eu,0xd1c50327u}},
        {63,1,  4,{0x3080331du,0xa254a959u,0x3f382833u,0x5a1ccd2eu,0xd1c50327u}},
        {63,1,  8,{0x5b37ece0u,0xfcfa99e3u,0x23aa0687u,0x76c51990u,0xce5b7d6bu}},
        {63,1, 16,{0x5b37ece0u,0xfcfa99e3u,0x23aa0687u,0x76c51990u,0xce5b7d6bu}},
        {63,1,255,{0x5b37ece0u,0xfcfa99e3u,0x23aa0687u,0x76c51990u,0xce5b7d6bu}},
        {65,0,  0,{0x03f8cb01u,0x551305a2u,0x693fb794u,0x6cdb01c6u,0x3ce2247bu}},
        {65,0,  1,{0xc54414fbu,0x551305a2u,0xb93d449eu,0x6cdb01c6u,0x4aca1b59u}},
        {65,1,  0,{0x3080331du,0xa254a959u,0x3f382833u,0x5a1ccd2eu,0xd1c50327u}},
        {65,1,  4,{0x34d1ad6du,0x331341d3u,0x07e5c97fu,0x1d6d5700u,0x1585b713u}},
        {65,1,  8,{0x5b37ece0u,0xfcfa99e3u,0x23aa0687u,0x76c51990u,0xce5b7d6bu}},
        {65,1, 16,{0x5b37ece0u,0xfcfa99e3u,0x23aa0687u,0x76c51990u,0xce5b7d6bu}},
        {65,1,255,{0x5b37ece0u,0xfcfa99e3u,0x23aa0687u,0x76c51990u,0xce5b7d6bu}},
    };
    const uint8_t ops[]={0x78,0x28,0x28,0x40,0x40};
    const int offsets[]={-5,-2,-1,0,1,3};
    for (const auto& s:sweeps) {
        if (s.clocks!=int(vic::lineCycles)) continue;
        int edge=2*s.clocks+(s.raster ? 0 : 11);
        if (s.sprites) {
            edge=s.clocks+(vic::ntsc ? 55 : 54);
            for (int mask=s.sprites;!(mask&1);mask>>=1) edge+=2;
        }
        for (int m=0;m<5;++m) for (bool single:{false,true}) {
            uint32_t hash=2166136261u;
            for (int dt=-7;dt<=(s.raster ? 3 : 2);++dt)
            for (int j=0;j<(s.raster ? 1 : 6);++j) {
                prepare();
                memory[0xd011]=memory[0xd015]=memory[0xd019]=memory[0xd01a]=0;
                memory[0xd012]=s.raster ? 48 : 0;
                for (int i=0;i<8;++i) memory[0xd001+2*i]=47;
                vic::hiddenRAM[0xfffe]=0;
                vic::hiddenRAM[0xffff]=0xc6;
                cia::chips[0]={};
                auto& cia1=cia::chips[0];
                cia1.write(4,edge-33+(s.raster ? 0 : offsets[j]));
                cia1.write(5,0);
                if (!s.raster) cia1.write(13,129);
                vic::phase=46*s.clocks+24;
                cpu.sp=0xfc;
                memory[0x1fd]=(m&1) ? 32 : 36;
                memory[0x1fe]=0;
                memory[0x1ff]=0xc5;
                // Preserve the probe addresses for IRQs before JMP C400.
                cpu.pc=s.raster ? 0xc077 : 0xc062;
                memset(memory+cpu.pc,0xea,0xc600-cpu.pc);
                auto* p=memory+cpu.pc;
                auto store=[&](uint8_t value,int addr) {
                    *p++=0xa9; *p++=value; *p++=0x8d;
                    *p++=uint8_t(addr); *p++=uint8_t(addr>>8);
                };
                store(25,0xdc0e);
                store(s.sprites,0xd015);
                if (s.raster) { store(1,0xd019); store(1,0xd01a); }
                else store(24,0xd011);
                *p++=(m&1) ? 0xea : 0x58;
                int delay=edge+dt-24-(s.raster ? 26 : 20)-3;
                if (delay&1) { *p++=0x24; *p++=2; delay-=3; }
                p+=delay/2;
                *p++=0x4c; *p++=0; *p++=0xc4;
                memory[0xc400]=ops[m];
                for (int end:{0xc430,0xc530}) {
                    memory[end]=0x4c;
                    memory[end+1]=0x30;
                    memory[end+2]=uint8_t(end>>8);
                }
                const uint8_t handler[]={0x68,0x29,4,0x8d,0,0x40,0x68,0x8d,1,0x40,
                                         0x68,0x8d,2,0x40,0x4c,14,0xc6};
                memcpy(memory+0xc600,handler,sizeof handler);
                memset(memory+0x4000,0,3);
                for (unsigned elapsed=0;elapsed<300;) elapsed+=cpu.emulate(single ? 1 : 300);
                for (int k=0;k<3;++k) hash=(hash^memory[0x4000+k])*16777619u;
            }
            assert(hash==s.hashes[m]);
        }
    }
    puts("SEI, PLP and RTI polling during bad-line and sprite DMA passed");
}

// x64sc 3.9. Read DC0D before carrying into DD0D. Move CLI and
// the indexed instruction across BA while CIA1 timer A expires.
static void indexedIRQTests() {
    for (int op:{0xbd,0xb1,0x9d,0x91,0xfe,0x1c}) for (bool sprite:{false,true})
    for (int dt=-4;dt<=3;++dt) for (int adj:{-4,-2,-1,0,1}) for (bool single:{false,true}) {
        prepare();
        memory[0xd011]=memory[0xd015]=memory[0xd019]=memory[0xd01a]=0;
        memory[0xd001]=47;
        vic::hiddenRAM[0xfffe]=0;
        vic::hiddenRAM[0xffff]=0xc6;
        int edge=sprite ? vic::lineCycles+(vic::ntsc ? 55 : 54) : 2*vic::lineCycles+11;
        cia::chips[0]=cia::chips[1]={};
        auto& cia1=cia::chips[0];
        cia1.write(4,edge-33+adj);
        cia1.write(5,0);
        cia1.write(13,129);
        memory[2]=0xed;
        memory[3]=0xdc;
        vic::phase=46*vic::lineCycles+24;
        const uint8_t start[]={0xa9,25,0x8d,14,0xdc,0xa9,uint8_t(sprite),0x8d,21,0xd0,
            0xa9,24,0x8d,17,0xd0,0xa2,32,0xa0,32,0xa9,0};
        auto* p=memory+cpu.pc;
        memcpy(p,start,sizeof start);
        p+=sizeof start;
        int delay=edge+dt-24-24-2;
        if (delay&1) { *p++=0x24; *p++=2; delay-=3; }
        p+=delay/2;
        *p++=0x58;
        int pc=int(p-memory);
        bool indirect=op==0xb1 || op==0x91;
        *p++=uint8_t(op);
        if (indirect) *p++=2;
        else { *p++=0xed; *p++=0xdc; }
        const uint8_t handler[]={0x68,0x68,0x8d,0,0x40,0x68,0x8d,1,0x40,
            0xad,13,0xdc,0x8d,2,0x40,0x4c,15,0xc6};
        memcpy(memory+0xc600,handler,sizeof handler);
        memset(memory+0x4000,0,3);
        for (unsigned elapsed=0;elapsed<300;) elapsed+=cpu.emulate(single ? 1 : 300);
        bool before=dt==1; // CLI's last clock was stalled
        bool lastRead=dt==-4 && !indirect;
        bool late=lastRead && adj==1;
        int expected=pc+(indirect ? 2 : 3);
        if (before) expected=pc;
        else if (late) expected+=op==0x9d;
        else if (op==0xfe || (lastRead && op!=0x9d)) expected=0;
        assert(memory[0x4000]+256*memory[0x4001]==expected);
        assert(memory[0x4002]==(before || late ? 129 : 0));
    }
    puts("Indexed CIA reads, stalled CLI and IRQ polling passed");
}

static void indexedIOTests() {
    // x64sc: crossing from D3FE into SID reads a mirror of D01E.
    // It clears the sprite collision bits but leaves the IRQ latched.
    for (int op:{0xbd,0xb9,0xb1,0xbe,0xbc,0xbf,0xb3,0xbb,0x1c,0x9d,0x99,0x91,
                 0x1e,0xfe,0x1f,0x13,0x1b,0x9f}) for (int lo:{0xfd,0xfe}) {
        prepare();
        memory[0xd01e]=3;
        memory[0xd019]=4;
        cpu.x=cpu.y=cpu.a=32;
        memory[2]=uint8_t(lo);
        memory[3]=0xd3;
        memory[cpu.pc]=uint8_t(op);
        memory[cpu.pc+1]=(op&0x1f)==0x11 || (op&0x1f)==0x13 ? 2 : uint8_t(lo);
        memory[cpu.pc+2]=0xd3;
        cpu.emulate(1);
        assert(memory[0xd01e]==(lo==0xfe ? 0 : 3) && (memory[0xd019]&4));
    }
    // Action Replay clocks IO1 from the VIC bus before the IO2 data
    // read. The same final address without a carry leaves bank 0 selected.
    assert(cart::hardware==cart::Normal && cart::rom.empty());
    cart::hardware=cart::ActionReplay;
    cart::rom.resize(4*16384);
    for (bool cross:{false,true}) for (int bank=1;bank<=3;++bank) {
        prepare();
        vic::phase=vic::lineCycles+20;
        memory[0x3fff]=uint8_t(bank<<3);
        cart::rom[0x1f0d]=0x55;
        cart::rom[bank*16384+0x1f0d]=uint8_t(0xa0+bank);
        cpu.x=cross ? 16 : 0;
        memory[cpu.pc]=0xbd;
        memory[cpu.pc+1]=cross ? 0xfd : 13;
        memory[cpu.pc+2]=cross ? 0xde : 0xdf;
        cpu.emulate(1);
        assert(cart::bank==unsigned(cross ? bank : 0));
        assert(cpu.a==(cross ? 0xa0+bank : 0x55));
    }
    cart::hardware=cart::Normal;
    cart::rom.clear();
    cart::reset();
    puts("Indexed VIC collision and Action Replay bank reads passed");
}

// x64sc 3.9. Time the store relative to BA falling on line 47
// (sprite 0) or 48 (bad line). At -3 the provisional read stalls.
// At -4 the write finishes during the warning, before the next fetch.
static void dmaStoreTests() {
    struct Pattern { uint8_t a,index; bool icr; int first,last; };
    const Pattern patterns[]={{0xf3,0x73,false,-8,5},{0x6b,0x77,false,-5,0},{0xf3,0x73,true,-5,2}};
    for (auto s:patterns) for (int op:{0x93,0x9b,0x9c,0x9e,0x9f})
    for (bool sprite:{false,true}) for (bool cross:{false,true})
    for (int dt=s.first;dt<=s.last;++dt) for (bool single:{false,true}) {
        prepare();
        memory[0xd011]=memory[0xd015]=memory[0xd019]=memory[0xd01a]=0;
        memory[0xd001]=47;
        memory[0xd012]=48;
        cia::chips[0]={};
        auto& cia1=cia::chips[0];
        cia1.write(4,s.icr ? 24 : 255);
        cia1.write(5,0);
        int base=s.icr ? (cross ? 0xdced : 0xdc0d) : (cross ? 0x5ef0 : 0x5e20);
        memory[2]=uint8_t(base);
        memory[3]=uint8_t(base>>8);
        int lo=(base+32)&255;
        if (!s.icr) for (int page=0x40;page<0x80;++page) memory[page*256+lo]=0xaa;
        vic::phase=46*vic::lineCycles+24;
        int edge=sprite ? vic::lineCycles+(vic::ntsc ? 55 : 54) : 2*vic::lineCycles+11;
        const uint8_t start[]={0xa9,uint8_t(s.icr ? 25 : 17),0x8d,14,0xdc,
            0xa9,uint8_t(sprite),0x8d,21,0xd0,0xa9,24,0x8d,17,0xd0,0xa2,0xfd,0x9a};
        auto* p=memory+cpu.pc;
        memcpy(p,start,sizeof start);
        p+=sizeof start;
        // AHX (zp),Y takes an extra clock to fetch the pointer.
        int delay=edge+dt-24-22-6-(op==0x93);
        if (delay&1) { *p++=0x24; *p++=2; delay-=3; }
        p+=delay/2;
        *p++=0xa9; *p++=s.a;
        *p++=0xa2; *p++=op==0x9c ? 32 : s.index;
        *p++=0xa0; *p++=op==0x9c ? s.index : 32;
        *p++=uint8_t(op);
        if (op==0x93) *p++=2;
        else { *p++=uint8_t(base); *p++=uint8_t(base>>8); }
        *p++=0xad; *p++=s.icr ? 13 : 4; *p++=0xdc;
        for (unsigned elapsed=0;elapsed<220;) elapsed+=cpu.emulate(single ? 1 : 220);
        assert(cpu.sp==(op==0x9b ? (s.a&s.index) : 0xfd));
        if (s.icr) {
            // The provisional read clears CIA1 even when the final
            // write goes to a different page.
            assert(cpu.a==0);
            continue;
        }
        int timer=sprite ? (vic::ntsc ? 154 : 157) : (vic::ntsc ? 95 : 99);
        assert(cpu.a==timer-dt+(dt==-4));
        int raw=(op==0x9c || op==0x9e) ? s.index : s.a&s.index;
        int masked=raw&0x5f;
        int dest=cross ? masked : 0x5e;
        for (int page=0x40;page<0x80;++page)
            assert(memory[page*256+lo]==(page==dest ? (dt==-3 ? raw : masked) : 0xaa));
    }
    puts("AHX, SHX, SHY and TAS during bad-line and sprite DMA passed");
}

// x64sc 3.9. Start the RMW from seven clocks before BA falls through
// four clocks after. Hash the register reads in start-clock order for INC,
// ASL abs,X, ASL and DEC abs,X. The indexed reads also touch I/O.
static void dmaRMWTests() {
    struct Sweep { int clocks; uint8_t sprite; uint16_t reg; uint32_t hashes[4]; };
    const Sweep sweeps[]={
        {63,0,0xd019,{0xeda403c9u,0xeda403c9u,0x43800729u,0x43800729u}},
        {63,0,0xd012,{0x52569841u,0x52569841u,0x93e11501u,0x93e11501u}},
        {63,0,0xd011,{0xd4c00636u,0x77d08521u,0x45564339u,0xed2b20cau}},
        {63,0,0xdc04,{0x52569841u,0x52569841u,0xc47cebcbu,0x9b70ebe0u}},
        {63,0,0xdc0e,{0x3050fa9du,0x3050fa9du,0x1281076du,0x1f1d16ddu}},
        {63,0,0xdc0d,{0x7a89e2d1u,0xee11c3d1u,0xcf61b2b1u,0xcf61b2b1u}},
        {63,1,0xd019,{0xb9280800u,0x9e2223a0u,0x2ff17242u,0x2ff17242u}},
        {63,1,0xd012,{0xfe044602u,0xed88e70cu,0x1f571572u,0x1f571572u}},
        {63,1,0xd011,{0x10278c06u,0xf489ede2u,0xdec94832u,0x9b8d2afeu}},
        {63,1,0xdc04,{0xfe044602u,0xfe044602u,0xdb0aff50u,0x707f8ecdu}},
        {63,1,0xdc0e,{0x4630fc92u,0x4630fc92u,0xb8d28c8eu,0x340d58e2u}},
        {63,1,0xdc0d,{0xf04f6a3cu,0xc9ce063cu,0x11365d28u,0x11365d28u}},
        {65,0,0xd019,{0xdfdf2bc5u,0xdfdf2bc5u,0x38834abdu,0x38834abdu}},
        {65,0,0xd012,{0x0f611931u,0x0f611931u,0xeca9bf59u,0xeca9bf59u}},
        {65,0,0xd011,{0x28c86cc9u,0x53700e61u,0x6afdec2du,0x8031ed02u}},
        {65,0,0xdc04,{0x0f611931u,0x0f611931u,0x28090083u,0xafee5970u}},
        {65,0,0xdc0e,{0x915d45f1u,0x915d45f1u,0x40acb38du,0xbefb5a71u}},
        {65,0,0xdc0d,{0xa72cc4c1u,0x1ab4a5c1u,0x5657c36du,0x5657c36du}},
        {65,1,0xd019,{0xa369bd74u,0x152b8cf4u,0x5a85bdfcu,0x5a85bdfcu}},
        {65,1,0xd012,{0xb4602860u,0xe0017b0au,0x94195738u,0x94195738u}},
        {65,1,0xd011,{0x929151d2u,0xf5932f80u,0x124307ecu,0x1ce3eabeu}},
        {65,1,0xdc04,{0xb4602860u,0xb4602860u,0xc33ffdd2u,0x19cdd391u}},
        {65,1,0xdc0e,{0x2a06cd4du,0x2a06cd4du,0x5f35686du,0x9d51defdu}},
        {65,1,0xdc0d,{0x70bf7e2bu,0xfd379d2bu,0x0787b95bu,0x0787b95bu}},
    };
    const uint8_t ops[]={0xee,0x1e,0x0e,0xde};
    for (const auto& s:sweeps) {
        if (s.clocks!=int(vic::lineCycles)) continue;
        int edge=s.sprite ? s.clocks+(vic::ntsc ? 55 : 54) : 2*s.clocks+11;
        for (int i=0;i<4;++i) for (bool single:{false,true}) {
            uint32_t hash=2166136261u;
            for (int dt=-7;dt<=4;++dt) {
                prepare();
                memory[0xd011]=memory[0xd015]=memory[0xd019]=memory[0xd01a]=0;
                memory[0xd001]=47;
                // With target 50, writing the old raster value back to
                // D012 can trigger a match before the modified write.
                memory[0xd012]=i<2 ? 48 : 50;
                cia::chips[0]={};
                auto& cia1=cia::chips[0];
                cia1.write(4,s.reg==0xdc0d ? edge-33 : 255);
                cia1.write(5,0);
                cia1.write(13,129);
                vic::phase=46*s.clocks+24;
                const uint8_t start[]={0xa9,17,0x8d,14,0xdc,0xa9,s.sprite,0x8d,21,0xd0,
                    0xa9,24,0x8d,17,0xd0,0xa9,15,0x8d,25,0xd0,0xa9,1,0x8d,26,0xd0,
                    0xa2,uint8_t(i>=2)};
                auto* p=memory+cpu.pc;
                memcpy(p,start,sizeof start);
                p+=sizeof start;
                // Align the effective read, allowing for the indexed dummy read.
                int delay=edge+dt-24-32-1-(i&1);
                if (delay&1) { *p++=0x24; *p++=2; delay-=3; }
                p+=delay/2; // prepare() fills the program area with NOPs
                auto emit=[&](uint8_t op,int addr) {
                    *p++=op; *p++=uint8_t(addr); *p++=uint8_t(addr>>8);
                };
                emit(ops[i],s.reg-(i==3));
                int dest=0x4000;
                for (int addr:{0xdc04,0xd012,0xd019,0xdc0d,0xdc0e,0xd011,0xdc04,0xd019}) {
                    emit(0xad,addr);
                    emit(0x8d,dest++);
                }
                if (i>=2) {
                    // Force a reload to observe the timer latch after both writes.
                    *p++=0xa9; *p++=16;
                    emit(0x8d,0xdc0e);
                    *p++=0xea;
                    for (int addr:{0xdc04,0xdc05}) {
                        emit(0xad,addr);
                        emit(0x8d,dest++);
                    }
                }
                for (unsigned elapsed=0;elapsed<350;) elapsed+=cpu.emulate(single ? 1 : 350);
                for (int j=0x4000;j<dest;++j) hash=(hash^memory[j])*16777619u;
            }
            assert(hash==s.hashes[i]);
        }
    }
    puts("VIC and CIA read-modify-write timing during bad-line and sprite DMA passed");
}

// x64sc 3.9. Hash the same eight I/O samples as dmaRMWTests, plus
// A and the pushed status. Exercise SLO/RLA/SRE/RRA/DCP/ISC in
// binary mode, then RRA/ISC in decimal mode with indirect and Y
// addressing. The Y cases cross from page DB to DC.
static void combinedRMWTests() {
    struct Probe { uint8_t op; uint32_t pal,ntsc; };
    const Probe probes[]={
        {0x0f,0xc8e3ce1eu,0x557ed93eu},
        {0x1f,0xb4183855u,0xde0cd848u},
        {0x2f,0xae4044a0u,0x697051c2u},
        {0x3f,0x8e38382bu,0xe60d7168u},
        {0x4f,0x1be8c8e8u,0xc8a85ddbu},
        {0x5f,0x4967ec6bu,0xe7f0894du},
        {0x6f,0x89006c0eu,0x2722ca0bu},
        {0x7f,0xfcbe3a1du,0x64dac03du},
        {0xcf,0x3eeb45d8u,0x2e145189u},
        {0xdf,0x993aa5bfu,0x0aa10347u},
        {0xef,0x13ef38edu,0xd16343cdu},
        {0xff,0xd4c763deu,0x65e48e73u},
        {0x63,0x23715bfeu,0xd29e6d65u},
        {0x73,0x23715bfeu,0xd29e6d65u},
        {0x7b,0x23715bfeu,0xd29e6d65u},
        {0xe3,0x8b580872u,0xbe2d2b14u},
        {0xf3,0x8b580872u,0xbe2d2b14u},
        {0xfb,0x8b580872u,0xbe2d2b14u},
    };
    for (auto probe:probes) for (bool single:{false,true}) {
        uint32_t hash=2166136261u;
        int mode=probe.op&31;
        bool decimal=mode!=15 && mode!=31;
        for (uint8_t sprite:{0,1}) for (int reg:{0xd019,0xdc04,0xdc0d}) {
            if (decimal && reg==0xd019) continue;
            int edge=sprite ? vic::lineCycles+(vic::ntsc ? 55 : 54) : 2*vic::lineCycles+11;
            for (int dt=decimal ? -5 : -7;dt<=(decimal ? 2 : 4);++dt) {
                prepare();
                memory[0xd011]=memory[0xd015]=memory[0xd019]=memory[0xd01a]=0;
                memory[0xd001]=47;
                memory[0xd012]=48;
                cia::chips[0]={};
                auto& cia1=cia::chips[0];
                cia1.write(4,reg==0xdc0d ? edge-33 : 255);
                cia1.write(5,0);
                cia1.write(13,129);
                int base=reg-((mode==19 || mode==27) ? 16 : 0);
                memory[2]=uint8_t(base);
                memory[3]=uint8_t(base>>8);
                cpu.y=16;
                vic::phase=46*vic::lineCycles+24+(decimal ? 12 : 0);
                const uint8_t start[]={0xa9,17,0x8d,14,0xdc,0xa9,sprite,0x8d,21,0xd0,
                    0xa9,24,0x8d,17,0xd0,0xa9,15,0x8d,25,0xd0,0xa9,1,0x8d,26,0xd0,0xa2,0};
                auto* p=memory+cpu.pc;
                memcpy(p,start,sizeof start);
                p+=sizeof start;
                int extra=decimal ? (mode==27 ? 13 : 14) : (mode==31);
                int delay=edge+dt-24-32-1-extra-8;
                if (delay&1) { *p++=0x24; *p++=2; delay-=3; }
                p+=delay/2;
                *p++=0xb8; *p++=0x38; *p++=decimal ? 0xf8 : 0xd8; // CLV, SEC, SED/CLD
                *p++=0xa9; *p++=0x59;
                auto emit=[&](uint8_t op,int addr) {
                    *p++=op; *p++=uint8_t(addr); *p++=uint8_t(addr>>8);
                };
                if (mode==3 || mode==19) { *p++=probe.op; *p++=2; }
                else emit(probe.op,base);
                *p++=0x08; emit(0x8d,0x4008); // PHP, STA
                *p++=0x68; emit(0x8d,0x4009); // PLA, STA
                int dest=0x4000;
                for (int addr:{0xdc04,0xd012,0xd019,0xdc0d,0xdc0e,0xd011,0xdc04,0xd019}) {
                    emit(0xad,addr);
                    emit(0x8d,dest++);
                }
                for (unsigned elapsed=0;elapsed<350;) elapsed+=cpu.emulate(single ? 1 : 350);
                if (mode==31 && reg==0xdc0d && dt>=-1) {
                    // SingleStepTests shows two reads of the same address.
                    // The first clears ICR, so the ALU sees zero. VICE
                    // reports the pending flags here. Verify on hardware.
                    static const uint8_t accum[]={0x59,1,0x59,0xd9,0,0,0x59,0x58};
                    static const uint8_t flags[]={0x34,0x34,0x34,0xb4,0,0,0x34,0x35};
                    assert(memory[0x4008]==accum[probe.op>>5]);
                    assert(memory[0x4009]==flags[probe.op>>5]);
                    continue;
                }
                for (int j=0x4000;j<0x400a;++j) hash=(hash^memory[j])*16777619u;
            }
        }
        assert(hash==(vic::ntsc ? probe.ntsc : probe.pal));
    }
    puts("Undocumented RMW timing, accumulator and flags passed");
}

// x64sc 3.9. Timer A starts on line 46, clock 30. Line 48 is a
// bad line. Trigger raster IRQ there or on the following line. BIT
// shifts the NOP stream by three clocks to cover both read phases.
static void badLineIRQTests() {
    // Thresholds are the first timer values where the handler reads
    // line 48/49, sees the VIC request, or misses the CIA underflow.
    // Without sprites, limit caps the stacked PC and stall marks the
    // first timer affected by the display fetch. With sprites, steps
    // lists each timer value where the stacked PC advances one byte.
    struct Sweep {
        int clocks;
        uint8_t target;
        bool shift;
        int line48,line49,vicOn,ciaOff,limit,stall;
        uint8_t sprites=0;
        int steps[14]={};
    };
    const Sweep sweeps[]={
        {63,48,0,85,171, 85,169,38,171},
        {63,48,1,85,171, 85,168,36,171},
        {63,49,0,85,102, 94,171,48,106},
        {63,49,1,85,101, 93,171,46,105},
        {65,48,0,86,171, 85,171,40,171},
        {65,48,1,85,171, 85,171,38,171},
        {65,49,0,86,108,100,171,51,110},
        {65,49,1,85,107, 99,171,49,109},
        // Sprites start on line 47. Compare full DMA with the first,
        // last, or six middle channels disabled.
        {63,49,0,78,78,78,178,0,0,255,{80,82,84}},
        {63,49,0,78,91,82,178,0,0,129,{80,82,84,91,93,95,97,104,154,156}},
        {63,49,0,78,78,78,178,0,0,127,{80,82,84,103}},
        {63,49,0,78,78,78,178,0,0,254,{80,82,84,86,148}},
        {63,49,1,78,78,78,178,0,0,255,{79,81,83,104}},
        {63,49,1,78,92,81,178,0,0,129,{79,81,83,90,92,94,96,98,153,155,157}},
        {63,49,1,78,78,78,178,0,0,127,{79,81,83,102,104}},
        {63,49,1,78,78,78,178,0,0,254,{79,81,83,85,104,149}},
        {65,49,0,78,78,78,178,0,0,255,{80,82,84,86,107,152}},
        {65,49,0,80,101,84,178,0,0,129,{80,82,84,86,93,95,97,99,101,108,158,160,162}},
        {65,49,0,78,80,78,178,0,0,127,{80,82,84,86,105,107,152}},
        {65,49,0,78,82,78,178,0,0,254,{80,82,84,86,88,107,152,154}},
        {65,49,1,78,79,78,178,0,0,255,{79,81,83,85,87,108}},
        {65,49,1,81,100,85,178,0,0,129,{79,81,83,85,87,94,96,98,100,107,152,159,161,163}},
        {65,49,1,78,81,78,178,0,0,127,{79,81,83,85,87,106,108}},
        {65,49,1,78,83,78,178,0,0,254,{79,81,83,85,87,89,108,153}},
    };
    for (const auto& s:sweeps) {
        if (s.clocks!=int(vic::lineCycles)) continue;
        int first=s.sprites ? 78 : 85, last=s.sprites ? 177 : 170;
        for (int timer=first;timer<=last;++timer) for (bool single:{false,true}) {
            prepare();
            memory[0xd011]=memory[0xd015]=memory[0xd019]=memory[0xd01a]=0;
            memory[0xd012]=s.target;
            if (s.sprites) for (int i=0;i<8;++i) memory[0xd001+2*i]=47;
            vic::hiddenRAM[0xfffe]=0;
            vic::hiddenRAM[0xffff]=0xc6;
            cia::chips[0]={};
            auto& cia1=cia::chips[0];
            cia1.write(4,timer);
            cia1.write(5,0);
            cia1.write(13,129);
            vic::phase=46*vic::lineCycles+24;
            const uint8_t start[]={0xa9,25,0x8d,14,0xdc,0xa9,s.sprites,0x8d,21,0xd0};
            const uint8_t display[]={0xa9,24,0x8d,17,0xd0,
                0xa9,15,0x8d,25,0xd0,0xa9,1,0x8d,26,0xd0,0x58,0x24,2};
            const uint8_t jump[]={0x4c,0,0xc4};
            const uint8_t handler[]={0xad,18,0xd0,0x8d,0,0x40,0xad,25,0xd0,0x29,129,0x8d,1,0x40,
                0xad,13,0xdc,0x29,129,0x8d,2,0x40,0x68,0x68,0x8d,3,0x40,0x68,0x8d,4,0x40,0x4c,31,0xc6};
            auto* code=memory+cpu.pc;
            size_t length=s.sprites ? sizeof start : 5;
            memcpy(code,start,length);
            memcpy(code+length,display,sizeof display);
            memcpy(code+length+sizeof display-(s.shift ? 0 : 2),jump,sizeof jump);
            memset(memory+0xc400,0xea,512);
            memcpy(memory+0xc600,handler,sizeof handler);
            memset(memory+0x4000,0,5);
            for (unsigned elapsed=0;elapsed<300;) elapsed+=cpu.emulate(single ? 1 : 300);
            assert(memory[0x4000]==47+(timer>=s.line48)+(timer>=s.line49));
            assert(memory[0x4001]==(timer>=s.vicOn ? 129 : 0));
            assert(memory[0x4002]==(timer<s.ciaOff ? 129 : 0));
            int pc;
            if (s.sprites) {
                pc=s.shift ? 25 : 27;
                for (int step:s.steps) if (step && timer>=step) ++pc;
            } else {
                // Three BA warning clocks and 40 fetch clocks.
                int lost=std::clamp(timer-s.stall+1,0,43);
                pc=std::min(s.limit,(timer-18-3*s.shift-lost)/2);
            }
            assert(memory[0x4003]==pc && memory[0x4004]==0xc4);
        }
    }
    puts("Bad-line and sprite DMA with competing CIA and raster IRQs passed");
}

// x64sc 3.9. CIA2 timer A interrupts the NOP stream at C400, IRQ
// handler at C500, or BRK entry. Hash the stacked B/I bits, PC low,
// PC high and CIA2 ICR bits 7/0 captured by the NMI handler at C600.
// A zero BRK offset selects the raster IRQ on line 248. The second
// group places BRK one or five clocks before BA falls, using BIT
// on NTSC to shift the instruction stream by three clocks.
static void dmaNMITests() {
    struct Sweep { int clocks; uint8_t sprites,brk; bool shift; int first,last; uint32_t hash; };
    const Sweep sweeps[]={
        {63,  0, 0,0,148,178,0x2d14c3b9u},
        {63,  4, 0,0,148,178,0xa94b3555u},
        {63,  8, 0,0,148,178,0x49c2bb5eu},
        {63,255, 0,0,148,178,0xcdd154a2u},
        {63,  0,64,0,148,178,0xb3129840u},
        {63,  4,64,0,148,178,0xd020815au},
        {63,  8,64,0,148,178,0xf58550f9u},
        {63,255,64,0,148,178,0x5e2676f0u},
        {65,  0, 0,0,148,178,0x92f06436u},
        {65,  4, 0,0,148,178,0x95b21e4au},
        {65,  8, 0,0,148,178,0x7d7ee3d7u},
        {65,255, 0,0,148,178,0x23144818u},
        {65,  0,64,0,148,178,0xb3129840u},
        {65,  4,64,0,148,178,0xf58550f9u},
        {65,  8,64,0,148,178,0x62149068u},
        {65,255,64,0,148,178,0x5868debcu},
        {63,  1,63,0,143,177,0x55936354u},
        {63,  4,65,0,143,177,0x9ccd3704u},
        {63,  8,66,0,143,177,0x9c6ed750u},
        {63,255,63,0,143,177,0x956c8678u},
        {63,  1,61,0,143,177,0x8a1c96f0u},
        {63,  4,63,0,143,177,0xf64a81adu},
        {63,  8,64,0,143,177,0x64ba2b1cu},
        {63,255,61,0,143,177,0xa0de1218u},
        {65,  1,64,1,143,177,0x592b5ebbu},
        {65,  4,66,1,143,177,0x10976eadu},
        {65,  8,67,1,143,177,0xcf6c1e2cu},
        {65,255,64,1,143,177,0x1a78ae38u},
        {65,  1,62,1,143,177,0x8ef120bbu},
        {65,  4,64,1,143,177,0x39b4ef9bu},
        {65,  8,65,1,143,177,0xf7e9d9f1u},
        {65,255,62,1,143,177,0x195c7394u},
    };
    for (const auto& s:sweeps) for (bool single:{false,true}) {
        if (s.clocks!=int(vic::lineCycles)) continue;
        uint32_t hash=2166136261u;
        for (int timer=s.first;timer<=s.last;++timer) {
            prepare();
            memory[0xd011]=memory[0xd015]=memory[0xd019]=memory[0xd01a]=0;
            memory[0xd012]=248;
            for (int i=0;i<8;++i) memory[0xd001+2*i]=247;
            vic::hiddenRAM[0xfffa]=vic::hiddenRAM[0xfffe]=0;
            vic::hiddenRAM[0xfffb]=0xc6;
            vic::hiddenRAM[0xffff]=0xc5;
            cia::chips[0]=cia::chips[1]={};
            auto& cia2=cia::chips[1];
            cia2.write(4,timer);
            cia2.write(5,0);
            cia2.write(13,129);
            vic::phase=245*vic::lineCycles+24;
            const uint8_t start[]={0xa9,25,0x8d,14,0xdd,0xa9,s.sprites,0x8d,21,0xd0,
                0xa9,15,0x8d,25,0xd0,0xa9,uint8_t(!s.brk),0x8d,26,0xd0,0x58,0x24,2};
            const uint8_t jump[]={0x4c,0,0xc4};
            const uint8_t handler[]={0x68,0x29,20,0x8d,0,0x40,0x68,0x8d,1,0x40,
                0x68,0x8d,2,0x40,0xad,13,0xdd,0x29,129,0x8d,3,0x40,0x4c,22,0xc6};
            memcpy(memory+cpu.pc,start,sizeof start);
            memcpy(memory+cpu.pc+sizeof start-(s.shift ? 0 : 2),jump,sizeof jump);
            memset(memory+0xc400,0xea,512);
            if (s.brk) memory[0xc400+s.brk]=0;
            memcpy(memory+0xc600,handler,sizeof handler);
            memset(memory+0x4000,0,4);
            for (unsigned elapsed=0;elapsed<300;) elapsed+=cpu.emulate(single ? 1 : 300);
            assert(memory[0x4003]==129);
            for (int i=0;i<4;++i) hash=(hash^memory[0x4000+i])*16777619u;
        }
        assert(hash==s.hash);
    }
    puts("CIA2 NMI timing during raster IRQ, BRK and sprite DMA passed");
}

// x64sc 3.9, raster IRQ on line 248 and a one-shot CIA1 timer.
// The optional BIT shifts the NOP stream three clocks relative to DMA.
// Steps are timer values where the saved PC advances by one byte.
static void dmaIRQTests() {
    struct Sweep { int clocks; uint8_t sprites; bool shift; int firstRaster,steps[9]; };
    const Sweep sweeps[]={
        {63,  0,0,145,{146,148,150,152,154,156}},
        {63,  4,0,145,{146,148,150,152}},
        {63,  8,0,145,{146,148,150,152}},
        {63, 16,0,145,{146,148,150,152,154}},
        {63,255,0,145,{146}},
        {63,  1,1,145,{147,154,156}},
        {63,  2,1,145,{147,149,156}},
        {63,  4,1,145,{147,149,151}},
        {63,  8,1,145,{147,149,151,153}},
        {63, 16,1,145,{147,149,151,153,155}},
        {63, 32,1,145,{147,149,151,153,155,157}},
        {63,255,1,145,{147}},
        {65,  0,0,150,{146,148,150,152,154,156,158,160,162}},
        {65,  4,0,146,{146,148,150,152,154,156,163}},
        {65,  8,0,146,{146,148,150,152,154,156,158}},
        {65, 16,0,148,{146,148,150,152,154,156,158,160}},
        {65,255,0,145,{146,148,150,152}},
        {65,  1,1,145,{147,149,151,158,160,162}},
        {65,  2,1,145,{147,149,151,153,160,162}},
        {65,  4,1,145,{147,149,151,153,155,162}},
        {65,  8,1,147,{147,149,151,153,155,157}},
        {65, 16,1,149,{147,149,151,153,155,157,159}},
        {65, 32,1,151,{147,149,151,153,155,157,159,161}},
        {65,255,1,145,{147,149,151}},
    };
    for (auto& s:sweeps) {
        if (s.clocks!=int(vic::lineCycles)) continue;
        for (int timer=145;timer<=(s.shift ? 168 : 175);++timer) {
            int pc=s.shift ? 62 : 63;
            for (int step:s.steps) if (step && timer>=step) ++pc;
            // PAL sprite 2 releases the bus at the line boundary. In this
            // window VICE stacks C442 for CIA alone and C443 for raster
            // alone, but C443 together. Keep the earlier request pending
            // hardware verification and check both sources independently.
            bool overlap=s.clocks==63 && s.sprites==4 && !s.shift && timer>=152 && timer<=156;
            for (int sources=overlap ? 1 : 3;sources<=3;++sources) for (bool single:{false,true}) {
                prepare();
                memory[0xd011]=memory[0xd015]=memory[0xd019]=memory[0xd01a]=0;
                memory[0xd012]=248;
                for (int i=0;i<8;++i) memory[0xd001+2*i]=247;
                vic::hiddenRAM[0xfffe]=0;
                vic::hiddenRAM[0xffff]=0xc6;
                cia::chips[0]={};
                auto& cia1=cia::chips[0];
                cia1.write(4,timer);
                cia1.write(5,0);
                if (sources&2) cia1.write(13,129);
                vic::phase=245*vic::lineCycles+24;
                const uint8_t start[]={0xa9,25,0x8d,14,0xdc,0xa9,s.sprites,0x8d,21,0xd0,
                    0xa9,15,0x8d,25,0xd0,0xa9,uint8_t(sources&1),0x8d,26,0xd0,
                    0x58,0x24,2};
                const uint8_t jump[]={0x4c,0,0xc4};
                const uint8_t handler[]={0xad,25,0xd0,0x29,129,0x8d,0,0x40,
                    0xad,13,0xdc,0x29,129,0x8d,1,0x40,0x68,0x68,0x8d,2,0x40,
                    0x68,0x8d,3,0x40,0x4c,25,0xc6};
                memcpy(memory+cpu.pc,start,sizeof start);
                memcpy(memory+cpu.pc+sizeof start-(s.shift ? 0 : 2),jump,sizeof jump);
                memset(memory+0xc400,0xea,512);
                memcpy(memory+0xc600,handler,sizeof handler);
                for (unsigned elapsed=0;elapsed<300;) elapsed+=cpu.emulate(single ? 1 : 300);
                int expected=overlap && (sources&2) ? 66 : pc;
                assert(memory[0x4002]==expected && memory[0x4003]==0xc4);
                assert(memory[0x4000]==(timer<s.firstRaster ? 0 : sources&1 ? 129 : 1));
                assert(memory[0x4001]==(sources&2 ? 129 : 1));
            }
        }
    }
    puts("Sprite DMA, raster IRQ and CIA timer overlap checks passed");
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
    for (auto& sweep:sweeps)
    for (int pattern=0;pattern<(sweep.multi && !sweep.farBorder ? 2 : 1);++pattern)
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

// A DMA halt leaves unshifted sprite bits. The reload clears them wherever
// other register or RAM writes happen to divide the scanline.
static void spriteReloadTests() {
    for (int sprite=0;sprite<8;++sprite) {
        prepare();
        vic::capture=true;
        int reload=((int(vic::spriteStart)*8-4+16*sprite)%vic::lineDots)+12;
        reload%=vic::lineDots;
        for (int split=std::max(1,reload-2);split<=reload+1;++split) {
            vic::pipe={};
            vic::dma={};
            vic::pipe.shift[sprite].bits=0x700000;
            vic::paint(100,split);
            vic::paint(100,vic::lineDots);
            assert(!vic::pipe.shift[sprite].bits);
        }
    }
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
    resetBusTests();
    interruptBusTests();
    stackBusTests();
    branchIOTests();
    branchPollTests();
    maskPollTests();
    indexedIRQTests();
    indexedIOTests();
    dmaStoreTests();
    dmaRMWTests();
    combinedRMWTests();
    badLineIRQTests();
    dmaNMITests();
    dmaIRQTests();
    vicMaskTests();
    penFrameTests();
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
    // CLV followed by PHP or BVC in a 19-clock loop on a uniform
    // track (x64sc 3.9, zone 0) captures two or one SO phases per
    // revolution of the sampling pattern. Sweep every phase directly.
    for (unsigned zone=0;zone<4;++zone) {
        unsigned period=32-2*zone;
        for (int op:{0x08,0x50,0x70}) {
            unsigned hits=0;
            for (unsigned edge=1;edge<=period;++edge) {
                drive::powerOn(dos1541Rom);
                drive::tracks[18].assign(8,0x55);
                drive::balance=7LL*machine::clockHz;
                drive::catchUp();
                auto& chip=drive::processor;
                chip.pc=0x200;
                drive::ram[0x200]=op;
                drive::ram[0x201]=2;
                drive::write(0x1c0c,0xee);
                drive::write(0x1c00,4|(zone<<5));
                drive::phase=period-edge;
                drive::balance=3LL*machine::clockHz;
                drive::catchUp();
                bool observed=op==8 ? (drive::ram[0x1fd]&64)!=0 :
                              (chip.pc==0x204)==(op==0x70);
                hits+=observed;
                assert(observed==(edge<=(op==8 ? 2u : 1u)));
                assert(chip.fOverflow==(edge<=3-drive::balance/machine::clockHz));
            }
            assert(hits==(op==8 ? 2u : 1u));
        }
    }
    puts("1541 byte-ready sampling on PHP, BVC and BVS passed");
    // STA $1800 must leave the serial port unchanged until cycle four.
    std::vector<uint8_t> blank(683*256);
    drive::mount(blank.data(),dos1541Rom);
    drive::balance=7LL*machine::clockHz;
    drive::catchUp(); // Finish reset before installing the test program.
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

    spriteReloadTests();
    selectVic("6567R8");
    spriteReloadTests();
    collisionIRQTests();
    ntscReuseTests();
    ntscWrapDMATests();
    resetBusTests();
    interruptBusTests();
    stackBusTests();
    branchIOTests();
    branchPollTests();
    maskPollTests();
    indexedIRQTests();
    indexedIOTests();
    dmaStoreTests();
    dmaRMWTests();
    combinedRMWTests();
    badLineIRQTests();
    dmaNMITests();
    dmaIRQTests();
    vicMaskTests();
    penFrameTests();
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
