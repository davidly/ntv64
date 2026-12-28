#pragma once
#include <array>
#include <cstdint>
#include <vector>

// Optional 1750 RAM expansion. Register numbers are offsets from $DF00.
// Keep the programmed addresses for autoload separate from live DMA counters.
namespace reu {
inline std::vector<uint8_t> ram;
inline std::array<uint8_t,11> reg{};
inline unsigned address,remaining;
inline uint16_t host;
inline bool enabled=false,armed=false,active=false;
inline void reset(bool present) {
    enabled=present;
    if (enabled) ram.resize(512*1024);
    reg={0x10,0x10,0,0,0,0,0,0xff,0xff,0x1f,0x3f};
    armed=active=false;
}
inline void interrupt() {
    if ((reg[9]&128) && (reg[9]&reg[0]&0x60)) reg[0]|=128;
}
inline uint8_t peek(unsigned n) {
    if (n>=reg.size()) return 255;
    return n==6 ? reg[n]|0xf8 : reg[n];
}
inline uint8_t read(unsigned n) {
    auto value=peek(n);
    if (!n) reg[0]&=31;
    return value;
}
inline void start() {
    armed=false;
    host=reg[2]+256*reg[3];
    address=reg[4]+256*reg[5]+65536*(reg[6]&7);
    remaining=reg[7]+256*reg[8];
    if (!remaining) remaining=65536;
    active=true;
}
inline void write(unsigned n,uint8_t v) {
    if (!n || n>=reg.size() || active) return;
    reg[n]=v;
    if (n==1) {
        armed=v&128;
        if (armed && (v&16)) start();
    }
    if (n==9) { reg[n]|=31; interrupt(); }
    if (n==10) reg[n]|=63;
}
inline void advance(bool mismatch) {
    if (!(reg[10]&128)) ++host;
    if (!(reg[10]&64)) address=(address+1)&0x7ffff;
    if (--remaining && !mismatch) return;
    if (mismatch) reg[0]|=32;
    if (!remaining) reg[0]|=64;
    if (!(reg[1]&32)) {
        reg[2]=host; reg[3]=host>>8;
        reg[4]=address; reg[5]=address>>8; reg[6]=address>>16;
        unsigned length=remaining ? remaining:1;
        reg[7]=length; reg[8]=length>>8;
    }
    reg[1]=(reg[1]&127)|16;
    active=false;
    interrupt();
}
}
