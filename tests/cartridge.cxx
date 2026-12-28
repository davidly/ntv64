// Original synthetic CRT images. No game or C64 firmware required.
#define main console_main
#include "../ntv64.cxx"
#undef main
#include <sstream>
#include <cassert>

static void word(std::string& s,unsigned value) {
    s+=char(value>>8);
    s+=char(value);
}
static std::string header(unsigned type,int exrom,int game) {
    std::string s="C64 CARTRIDGE   ";
    word(s,0); word(s,64); word(s,0x100); word(s,type);
    s+=char(exrom); s+=char(game);
    s.resize(64);
    return s;
}
static std::string chip(unsigned bank,unsigned addr,int value,unsigned size=8192) {
    std::string s="CHIP";
    word(s,0); word(s,size+16); word(s,0); word(s,bank);
    word(s,addr); word(s,size);
    return s+std::string(size,char(value));
}
static bool mount(const std::string& bytes) {
    std::istringstream in(bytes);
    return cart::load(in);
}
static void store(unsigned addr,int value) {
    // Run LDA/STA in low RAM to exercise the CPU's I/O and RAM write paths.
    uint8_t code[]={0xa9,uint8_t(value),0x8d,uint8_t(addr),uint8_t(addr>>8)};
    cpu.pc=0x200;
    memcpy(memory+cpu.pc,code,sizeof code);
    cpu.emulate(6);
    assert(cpu.pc==0x205);
}

static void expansion() {
    reset();
    reu::reset(true);
    auto setup=[](unsigned host,unsigned address,unsigned length,unsigned control=0) {
        store(0xdf02,host);
        store(0xdf03,host>>8);
        store(0xdf04,address);
        store(0xdf05,address>>8);
        store(0xdf06,address>>16);
        store(0xdf07,length);
        store(0xdf08,length>>8);
        store(0xdf0a,control);
    };
    auto finish=[](int cycles) {
        auto pc=cpu.pc;
        assert(reu::active);
        cpu.emulate(cycles);
        assert(!reu::active && cpu.pc==pc);
    };
    assert(banking::peek(0xdf00)==0x10);
    memory[0x400]=5;
    memory[0x401]=6;
    setup(0x400,0x7ffff,2);
    store(0xdf01,0xb0); // stash, autoload
    finish(2);
    assert(reu::ram[0x7ffff]==5 && reu::ram[0]==6);
    assert(banking::peek(0xdf07)==2 && reu::read(0)==0x50);
    assert(banking::peek(0xdf00)==0x10);
    store(0xdf02,10);
    store(0xdf01,0x81); // deferred fetch
    assert(!reu::active && !memory[0x40a]);
    store(0xff00,1);
    finish(2);
    assert(memory[0x40a]==5 && memory[0x40b]==6);
    assert(reu::read(0)==0x50 && banking::peek(0xdf07)==1);
    setup(0x400,0,1);
    store(0xdf01,0x92); // swap
    finish(2);
    assert(memory[0x400]==6 && reu::ram[0]==5);
    reu::read(0);
    setup(0x400,0,2);
    store(0xdf09,0xa0);
    store(0xdf01,0x93); // mismatch IRQ
    finish(2); // verify checks the final byte after a penultimate mismatch
    assert(banking::peek(0xdf00)==0xb0);
    assert(reu::host==0x401 && reu::address==1 && reu::remaining==1);
    uint8_t readStatus[]={0xad,0,0xdf};
    cpu.pc=0x200;
    memcpy(memory+cpu.pc,readStatus,3);
    cpu.emulate(4);
    assert(cpu.a==0xb0 && banking::peek(0xdf00)==0x10);
    // A matching final byte also signals end of transfer.
    reu::ram[1]=memory[0x401];
    setup(0x400,0,2);
    store(0xdf01,0x93);
    finish(2);
    assert(reu::read(0)==0xf0);
    // A partial length write restores the other programmed byte.
    store(0xdf08,0);
    assert(reu::peek(7)==2);
    setup(0x500,0,32,64); // fixed expansion address
    store(0xdf01,0x91);
    finish(32);
    assert(std::count(memory+0x500,memory+0x520,5)==32);
    setup(0x400,0,0,128); // fixed host address and 64K length
    store(0xdf01,0x90);
    for (int i=0;i<16 && reu::active;++i) cpu.emulate(8192);
    assert(!reu::active && reu::ram[65535]==6 && reu::ram[65536]==0);
    // DMA can exchange physical RAM beneath the 6510 registers
    // without changing the CPU port or switching out I/O.
    store(0,0x2f);
    store(1,0x35);
    auto lo=memory[0],hi=memory[1];
    reu::ram[0]=0xff;
    reu::ram[1]=0;
    setup(0,0,2);
    store(0xdf01,0x92);
    finish(4);
    assert(reu::ram[0]==lo && reu::ram[1]==hi);
    assert(memory[0]==255 && memory[1]==0);
    assert(banking::peek(0)==0x2f && banking::peek(1)==0x35);
    reu::reset(false);
    puts("1750 REU stash, fetch, swap, verify, IRQ, autoload and fixed addresses passed");
}

static uint8_t readCart(unsigned address) {
    cpu.pc=0x200;
    memory[0x200]=0xad;
    memory[0x201]=uint8_t(address);
    memory[0x202]=uint8_t(address>>8);
    cpu.emulate(4);
    assert(cpu.pc==0x203);
    return cpu.a;
}

static std::string banks(unsigned type,unsigned count) {
    auto image=header(type,0,1);
    unsigned size=type==1 || type==19 ? 8192 : 16384;
    for (unsigned i=0;i<count;++i) {
        auto block=chip(i,0x8000,0x10+i,size);
        block[16+0x1e42]=char(0x20+i);
        block[16+0x1f42]=char(0x30+i);
        if (size==16384) block[16+8192]=char(0x40+i);
        // NMI handler records its ROM bank, then jumps into low RAM.
        const uint8_t handler[]={0xa9,uint8_t(i+1),0x8d,0,4,0x4c,0,3};
        memcpy(&block[16+size-8192+0x100],handler,sizeof handler);
        block[16+size-6]=0;
        block[16+size-5]=char(0xe1);
        block[16+size-4]=0;
        block[16+size-3]=char(0xe2);
        image+=block;
    }
    return image;
}

static void freezerTests() {
    using banking::peek;
    for (unsigned type:{1u,3u,20u}) {
        assert(mount(banks(type,4)));
        reset();
        banking::direction=0x2f;
        banking::latch=0x37;
        memory[0x8000]=0xab;
        if (type==1) {
            assert(cart::mode==cart::Low && peek(0x8000)==0x10);
            for (int b=0;b<4;++b) {
                store(0xde42,1+8*b);
                assert(peek(0x8000)==0x10+b && peek(0xa000)==0x10+b);
                assert(readCart(0xdf42)==0x30+b);
            }
            store(0xde00,0x21);
            store(0x8000,0xfa);
            store(0xdf42,0x5a);
            assert(peek(0x9f42)==0x5a && memory[0x8000]==0xab);
            store(0x9f42,0xa5);
            assert(readCart(0xdf42)==0xa5);
        } else if (type==3) {
            assert(cart::mode==cart::Both && peek(0xa000)==0x40);
            store(0xdffe,0x43);
            assert(cart::bank==0);
            for (int b=0;b<4;++b) {
                store(0xdfff,0x40+b);
                assert(peek(0x8000)==0x10+b && peek(0xa000)==0x40+b);
                assert(readCart(0xde42)==0x20+b && readCart(0xdf42)==0x30+b);
            }
        } else {
            assert(cart::mode==cart::Ultimax && cpu.pc==0xe200);
            store(0x9e42,0xbe);
            assert(readCart(0xde42)==0x20 && peek(0x9e42)==0xbe);
            store(0x8000,0xfa);
            assert(memory[0x8000]==0xab);
            for (int b=0;b<4;++b) {
                store(0xde42,2+4*(b&1)+8*(b&2));
                assert(peek(0x8000)==0x10+b && peek(0xa000)==0x40+b);
                assert(readCart(0xde42)==0x20+b);
            }
        }
        unsigned reg=type==3 ? 0xdfff : 0xde00;
        uint8_t disable=type==3 ? 0xf2 : type==1 ? 0x46 : 9;
        store(reg,disable);
        store(reg,0);
        assert(cart::mode==cart::Off && peek(0x8000)==0xab);
        // Freeze with maskable interrupts disabled. The handler must
        // restore the stack, mapping and PC via a RAM trampoline.
        const uint8_t resume[]={0xa9,disable,0x8d,uint8_t(reg),uint8_t(reg>>8),0x40};
        memcpy(memory+0x300,resume,sizeof resume);
        cpu.pc=0x4567;
        cpu.fInterruptDisable=true;
        auto sp=cpu.sp;
        for (int repeat=0;repeat<2;++repeat) {
            memory[0x400]=0;
            cart::freeze();
            assert(cart::mode==cart::Ultimax && peek(0x8000)==(type==3 ? 0x12 : 0xfa));
            cpu.emulate(7);
            assert(cpu.pc==0xe100 && cpu.sp==uint8_t(sp-3));
            cart::freeze();
            cpu.emulate(21);
            assert(memory[0x400]==(type==3 ? 3 : 1));
            assert(cpu.pc==0x4567 && cpu.sp==sp && cart::mode==cart::Off);
        }
        reset();
        assert(!cart::locked && !cart::nmiPending && cart::bank==0);
        assert(!mount(banks(type,3)) && cart::hardware==type);
    }
    assert(!mount(banks(3,8)) && !mount(banks(20,4).substr(0,1000)));
    assert(mount(banks(3,16)));
    reset();
    store(0xdfff,0x4f);
    assert(peek(0xa000)==0x4f);
    store(0xdfff,0x1f);
    cpu.emulate(7);
    assert(cpu.pc==0xe100 && cart::bank==15);
    assert(mount(banks(20,8)));
    reset();
    store(0xde00,0x36);
    assert(peek(0x8000)==0x17 && peek(0xa000)==0x47);
    assert(mount(banks(19,128)));
    reset();
    store(0xde00,127);
    assert(peek(0x8000)==0x8f);
    store(0xde00,128);
    assert(cart::mode==cart::Off);
    store(0xde00,1);
    assert(peek(0x8000)==0x11);
    assert(!mount(banks(19,3)) && !mount(banks(1,5)));
    puts("Action Replay, Final III, Super Snapshot, freezer NMI/RTI and Magic Desk passed");
}

int main() {
    expansion();
    freezerTests();
    using banking::peek;
    auto low=header(0,0,1)+chip(0,0x8000,0x51);
#ifndef NTV64_NO_FIRMWARE
    // The real KERNAL recognizes CBM80 and jumps through the cold vector.
    const uint8_t cold[]={9,128,9,128,0xc3,0xc2,0xcd,0x38,0x30,
                          0xa9,42,0x8d,0,4,0x4c,14,128};
    auto boot=low;
    memcpy(&boot[80],cold,sizeof cold);
    assert(mount(boot));
    reset();
    for (int i=0;i<100 && memory[0x400]!=42;++i) cpu.emulate(2000);
    assert(memory[0x400]==42 && cpu.pc==0x800e);
#endif
    assert(mount(low));
    reset();
    banking::direction=0x2f;
    banking::latch=0x37;
    store(0x8000,42);
    assert(peek(0x8000)==0x51 && peek(0xa000)==basicRom[0]);
    assert(vic::source(0x0000)==memory);
    banking::latch=0x36;
    assert(peek(0x8000)==42);
    auto both=header(0,0,0)+chip(0,0x8000,0x52)+chip(0,0xa000,0x53);
    assert(mount(both));
    store(0xa000,43);
    assert(peek(0x8000)==42 && peek(0xa000)==0x53);
    banking::latch=0x37;
    assert(peek(0x8000)==0x52);
    banking::latch=0x31;
    assert(peek(0xa000)==43 && peek(0xd000)==vic::hiddenRAM[0xd000]);
    assert(mount(header(0,0,0)+chip(0,0x8000,75,16384)));
    banking::latch=0x37;
    assert(peek(0xbfff)==75);

    auto high=chip(0,0xe000,0x54);
    high[high.size()-4]=0x23;
    high[high.size()-3]=char(0xe1);
    assert(mount(header(0,1,0)+high));
    reset();
    assert(cpu.pc==0xe123 && !banking::kernal());
    banking::direction=255; banking::latch=0;
    assert(banking::io() && peek(0x8000)==255 && peek(0xe000)==0x54);
    store(0x1000,5);
    assert(!memory[0x1000] && peek(0x1000)==255);
    assert(*vic::source(0x3000)==0x54 && *vic::source(0x3ffc)==0x23);
    assert(mount(header(0,1,0)+chip(0,0x8000,99)+high));
    assert(peek(0x8000)==99);

    auto ocean=header(5,0,0);
    for (unsigned i=0;i<64;++i) {
        if (i==32) {
            assert(mount(ocean));
            reset();
            store(0xde00,63);
            assert(peek(0x8000)==31 && peek(0xa000)==31);
        }
        ocean+=chip(i,i<16?0x8000:0xa000,i);
    }
    assert(mount(ocean));
    store(0xde00,63);
    assert(peek(0x8000)==63 && peek(0xa000)==basicRom[0]);
    reset();
    assert(peek(0x8000)==0);

    assert(mount(header(32,1,0)+high+chip(3,0x8000,12)+chip(3,0xa000,13)));
    reset();
    assert(cpu.pc==0xe123);
    store(0xde00,0x83);
    assert(peek(0xe000)==13 && peek(0x8000)==12);
    store(0xde02,7);
    assert(peek(0xa000)==13 && banking::kernal());
    store(0xdf12,111);
    store(0xde02,6);
    assert(peek(0x8000)==12 && peek(0xa000)==basicRom[0]);
    store(0xde02,4);
    assert(peek(0x8000)==0 && peek(0xdf12)==111);
    store(0xde02,7);
    store(0xde00,1);
    assert(peek(0x8000)==255 && peek(0xa000)==255);
    reset();
    assert(cpu.pc==0xe123 && cart::bank==0);
    // Execute a real bank switch from Ultimax ROM. The next opcode must
    // come from bank 3 at the same PC, then reset must restore bank 0.
    auto next=chip(3,0xa000,0xea);
    const uint8_t selectBank[]={0xa9,3,0x8d,0,0xde};
    const uint8_t marker[]={0xa9,91,0x8d,0,4};
    memcpy(&high[16+0x123],selectBank,sizeof selectBank);
    memcpy(&next[16+0x128],marker,sizeof marker);
    assert(mount(header(32,1,0)+high+next));
    reset();
    cpu.emulate(12);
    assert(memory[0x400]==91 && cart::bank==3);
    reset();
    assert(cart::bank==0 && cpu.pc==0xe123);
    assert(!mount(low.substr(0,low.size()-1)));
    assert(!mount(low+"C") && !mount(low+chip(0,0x8000,1)));
    assert(!mount(header(32,1,0)+chip(64,0xe000,0)));
    assert(!mount(header(1,0,1)+chip(0,0x8000,0)));
    assert(!mount(header(0,0,1)+chip(0,0x9000,0)));
    assert(!mount(header(0,0,0)+chip(0,0x8000,0)));
    assert(!mount("bad") && cart::mode==cart::Ultimax && peek(0xfffc)==0x23);
    // Raw ROM checksums computed independently with Python zlib. Reverse
    // CHIP order and exclude the mirrored high halves of Action Replay.
    const videoChoice::Entry testDB[]={{32768,0x88da9937,videoChoice::NTSC},
                                        {131072,0x8eb84809,videoChoice::PAL}};
    for (unsigned n:{4,8}) {
        auto crt=header(n==4 ? cart::ActionReplay : cart::SuperSnapshot,0,1);
        for (int i=int(n)-1;i>=0;--i) crt+=chip(i,0x8000,i,n==4 ? 8192 : 16384);
        assert(mount(crt));
        videoChoice::start(nullptr);
        videoChoice::cartridge(testDB);
        assert(videoChoice::selected==(n==4 ? videoChoice::NTSC : videoChoice::PAL));
        videoChoice::selected=videoChoice::PAL;
        videoChoice::cartridge(testDB);
        assert(videoChoice::selected==videoChoice::PAL);
    }
    puts("CRT video database passed");
    puts("CRT parser, 8K, 16K, Ultimax, Ocean and EasyFlash passed");
}
