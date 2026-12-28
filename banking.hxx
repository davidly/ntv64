#pragma once
#include "vic.hxx"
#include "reu.hxx"

// Stock 6510 port. Inputs on the banking pins are pulled
// high. Keep the output latch separate from the value read at $0001.
namespace banking {
// The port belongs to the CPU. VIC, REU and physical loads see the
// two RAM bytes beneath it. P3/P6/P7 retain their last driven levels.
inline uint8_t direction=0, latch=0;
inline uint8_t floating=0, sidBus=0;
inline uint8_t port() { return (latch&direction)|((0x17|floating)&~direction); }
inline bool kernal() { return cart::mode!=cart::Ultimax && (port()&2); }
inline bool io() { return cart::mode==cart::Ultimax || ((port()&4) && (port()&3)); }
inline bool underROM(uint16_t a) {
    return (a>=0xa000 && a<0xc000) || a>=0xe000;
}
// Side-effect-free view for instruction tracing and ordinary RAM/ROM reads.
inline uint8_t peek(uint16_t a) {
    if (cart::mode!=cart::Off && a>=0x1000) {
        if (cart::mode==cart::Ultimax) {
            if (a>=0xe000) return cart::page(true)[a&8191];
            if ((a&0xe000)==0x8000) return cart::page(false)[a&8191];
            if (a<0xd000) return 0xff;
        } else {
            if ((a&0xe000)==0x8000 && (port()&3)==3) return cart::page(false)[a&8191];
            if (cart::mode==cart::Both && (a&0xe000)==0xa000 && (port()&2))
                return cart::page(true)[a&8191];
        }
    }
    if (a<2) return a ? port() : direction;
    if (a<0xa000) return memory[a];
    unsigned pins=port();
    if (a<0xc000 && (pins&3)!=3) return vic::hiddenRAM[a];
    if (a>=0xe000 && !(pins&2)) return vic::hiddenRAM[a];
    if ((a&0xf000)==0xd000) {
        if (!io()) {
            if (!(pins&3) || (cart::mode==cart::Both && !(pins&2))) return vic::hiddenRAM[a];
            return characterROM[a&4095];
        }
        if (a>=0xdf00 && reu::enabled) return reu::peek(a&31);
        if (a>=0xde00 && cart::drivesIO(a)) return cart::readIO(a);
        // Undriven IO1/IO2. Approximate the floating
        // data bus with high bits rather than retaining previous writes.
        if (a>=0xde00) return 0xff;
    }
    return memory[a];
}
// The host PRG loader writes physical RAM without touching I/O registers.
inline uint8_t& ram(uint16_t a) {
    return underROM(a) || (a&0xf000)==0xd000 ? vic::hiddenRAM[a] : memory[a];
}
}
