#pragma once
#include "vic.hxx"

// Stock 6510 port, no cartridge. Inputs on the banking pins are pulled
// high. Keep the output latch separate from the value read at $0001.
namespace banking {
inline uint8_t port() { return (memory[1]&memory[0])|(0x17&~memory[0]); }
inline bool kernal() { return port()&2; }
inline bool io() { return (port()&4) && (port()&3); }
inline bool underROM(uint16_t a) {
    return (a>=0xa000 && a<0xc000) || a>=0xe000;
}
// Side-effect-free view for instruction tracing and ordinary RAM/ROM reads.
inline uint8_t peek(uint16_t a) {
    if (a<0xa000) return a==1 ? port() : memory[a];
    unsigned pins=port();
    if (a<0xc000 && (pins&3)!=3) return vic::hiddenRAM[a];
    if (a>=0xe000 && !(pins&2)) return vic::hiddenRAM[a];
    if ((a&0xf000)==0xd000) {
        if (!(pins&3)) return vic::hiddenRAM[a];
        if (!(pins&4)) return characterROM[a&4095];
        // No cartridge or REU drives IO1/IO2. Approximate the floating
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
