#pragma once
#include <array>
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <istream>
#include <vector>

namespace cart {
enum Mode { Off, Ultimax, Low, Both };
enum Hardware { Normal=0, ActionReplay=1, FinalIII=3, Ocean=5, MagicDesk=19, SuperSnapshot=20, EasyFlash=32 };
inline Mode mode=Off, startup=Off;
inline unsigned hardware=Normal, bank=0, mask=0;
inline std::vector<uint8_t> rom;
inline std::array<uint8_t,8192> ram{};
inline bool ramLow=false, locked=false, nmiPending=false, nmiHeld=false;
inline bool freezer(unsigned type) {
    return type==ActionReplay || type==FinalIII || type==SuperSnapshot;
}
inline Mode pins(bool exromHigh,bool gameHigh) {
    return exromHigh ? (gameHigh ? Off : Ultimax) : (gameHigh ? Low : Both);
}
inline void freeze() {
    if (!freezer(hardware) || nmiHeld) return;
    locked=false;
    mode=Ultimax;
    if (hardware!=FinalIII) bank=0;
    ramLow=hardware!=FinalIII;
    nmiHeld=nmiPending=true;
}
inline void reset() {
    locked=nmiPending=nmiHeld=false;
    ramLow=hardware==SuperSnapshot;
    mode=startup;
    bank=0;
}
inline const uint8_t *page(bool high) {
    if (!high && ramLow) return ram.data();
    return rom.data()+bank*16384+(high?8192:0);
}
// IO1/IO2 address decoding is independent of the CPU ROM selects.
inline bool drivesIO(uint16_t a) {
    if (hardware==FinalIII) return true;
    if (a<0xdf00) return hardware==SuperSnapshot && !locked;
    return hardware==EasyFlash || (hardware==ActionReplay && !locked);
}
inline uint8_t readIO(uint16_t a) {
    if (hardware==EasyFlash) return ram[a&255];
    if (hardware==ActionReplay && ramLow) return ram[a&8191];
    // Super Snapshot IO1 stays on ROM even when ROML is replaced by RAM.
    return rom[bank*16384+(a&8191)];
}
inline void write(uint16_t a,uint8_t value) {
    if (locked) return;
    if (hardware==ActionReplay) {
        if (a>=0xdf00) {
            if (ramLow) ram[a&8191]=value;
            return;
        }
        bank=(value>>3)&3;
        ramLow=value&32;
        locked=value&4;
        if (value&64) nmiHeld=false;
        mode=pins(value&2,!(value&1));
        // Approximate simultaneous RAM selection by exposing cart RAM.
        if (ramLow && mode==Off) mode=Low;
        return;
    }
    if (hardware==FinalIII && a==0xdfff) {
        bank=value&mask;
        mode=pins(value&16,value&32);
        locked=value&128;
        if (!(value&64) && !nmiHeld) nmiPending=true;
        nmiHeld=!(value&64);
        return;
    }
    if (hardware==SuperSnapshot && a<0xdf00) {
        bank=((value>>2&1)|(value>>3&6))&mask;
        ramLow=!(value&2);
        mode=pins(ramLow,value&1);
        locked=value&8;
        if (value&1) nmiHeld=false;
        return;
    }
    if (hardware==MagicDesk && a<0xdf00) {
        bank=value&mask;
        mode=(value&128) ? Off : Low;
        return;
    }
    if (hardware==Ocean && a==0xde00) bank=value&mask;
    if (hardware!=EasyFlash) return;
    if (a>=0xdf00) ram[a&255]=value;
    else if (!(a&2)) bank=value&63;
    else {
        // Boot jumper fitted. Bit 2 hands GAME control to bit 0.
        bool game=!(value&4) || (value&1);
        mode=(value&2) ? (game?Both:Low) : (game?Ultimax:Off);
    }
}

// CRT fields are big endian. Build a candidate off to the side so a
// truncated or unsupported cartridge never replaces a mounted image.
inline bool load(std::istream& file) {
    uint8_t h[64];
    auto read=[&](unsigned size) { return bool(file.read(reinterpret_cast<char*>(h),size)); };
    auto word=[&](int i) { return unsigned(h[i])*256+h[i+1]; };
    auto length=[&](int i) { return word(i)*65536u+word(i+2); };
    if (!read(64) || memcmp(h,"C64 CARTRIDGE   ",16) || length(16)!=64 ||
        h[24]>1 || h[25]>1) return false;
    unsigned type=word(22);
    Mode initial=pins(h[24],h[25]);
    if (type==EasyFlash || type==SuperSnapshot) initial=Ultimax;
    else if (type==FinalIII) initial=Both;
    else if (type==ActionReplay || type==MagicDesk) initial=Low;
    else if (type==Ocean) initial=Low;
    else if (type!=Normal || initial==Off) return false;
    unsigned limit=64;
    if (type==Normal) limit=1;
    if (type==ActionReplay) limit=4;
    if (type==FinalIII) limit=16;
    if (type==SuperSnapshot) limit=8;
    if (type==MagicDesk) limit=128;
    std::vector<uint8_t> data(limit*16384,0xff);
    unsigned used[128]={},banks=0;
    while (file.peek()!=std::istream::traits_type::eof()) {
        if (!read(16) || memcmp(h,"CHIP",4)) return false;
        unsigned b=word(10),addr=word(12),size=word(14);
        if (length(4)!=16+size || (word(8)!=0 && word(8)!=2) ||
            b>=limit) return false;
        bool high=addr==0xa000 || addr==0xe000;
        if (!high && addr!=0x8000) return false;
        if (size!=8192 && !(size==16384 && !high)) return false;
        if ((type==ActionReplay || type==MagicDesk) && (high || size!=8192)) return false;
        if ((type==FinalIII || type==SuperSnapshot) && size!=16384) return false;
        if (type==Ocean && size!=8192) return false;
        if (type==Normal && high && addr!=(initial==Ultimax?0xe000:0xa000)) return false;
        // Ocean uses a single bank number for both ROM selects.
        if (type==Ocean) high=false;
        unsigned slots=size==16384?3:(high?2:1);
        if (used[b]&slots) return false;
        used[b]|=slots;
        banks=std::max(banks,b+1);
        auto dest=data.data()+b*16384+(high?8192:0);
        if (!file.read(reinterpret_cast<char*>(dest),size)) return false;
        if (type==Ocean || type==ActionReplay) std::copy_n(dest,8192,dest+8192);
    }
    if (file.bad() || !banks || !used[0]) return false;
    if (type==Normal && ((initial==Low && used[0]!=1) ||
        (initial==Both && used[0]!=3) || (initial==Ultimax && !(used[0]&2)))) return false;
    if (type==EasyFlash && !(used[0]&2)) return false;
    if (type==Ocean && banks<64) initial=Both;
    if (freezer(type) || type==MagicDesk || type==Ocean) {
        if (banks&(banks-1)) return false;
        if (freezer(type) && banks!=4 && banks!=limit) return false;
        for (unsigned i=0;i<banks;++i) if (!used[i]) return false;
    }
    hardware=type;
    startup=initial;
    mask=banks-1;
    rom.swap(data);
    ram.fill(0);
    reset();
    return true;
}
}
