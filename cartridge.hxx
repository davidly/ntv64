#pragma once
#include <array>
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <istream>
#include <vector>

namespace cart {
enum Mode { Off, Ultimax, Low, Both };
enum Hardware { Normal=0, Ocean=5, EasyFlash=32 };
inline Mode mode=Off, startup=Off;
inline unsigned hardware=Normal, bank=0, mask=0;
inline std::vector<uint8_t> rom;
inline std::array<uint8_t,256> ram{};
inline void reset() {
    mode=startup;
    bank=0;
}
inline const uint8_t *page(bool high) {
    return rom.data()+bank*16384+(high?8192:0);
}
inline void write(uint16_t a,uint8_t value) {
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
    Mode initial=h[24] ? (h[25]?Off:Ultimax) : (h[25]?Low:Both);
    if (type==EasyFlash) initial=Ultimax;
    else if (type==Ocean) initial=Low;
    else if (type!=Normal || initial==Off) return false;
    std::vector<uint8_t> data(type==Normal?16384:64*16384,0xff);
    unsigned used[64]={},banks=0;
    while (file.peek()!=std::istream::traits_type::eof()) {
        if (!read(16) || memcmp(h,"CHIP",4)) return false;
        unsigned b=word(10),addr=word(12),size=word(14);
        if (length(4)!=16+size || (word(8)!=0 && word(8)!=2) ||
            b>=64 || (type==Normal && b)) return false;
        bool high=addr==0xa000 || addr==0xe000;
        if (!high && addr!=0x8000) return false;
        if (size!=8192 && !(size==16384 && !high)) return false;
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
        if (type==Ocean) std::copy_n(dest,8192,dest+8192);
    }
    if (file.bad() || !banks || !used[0]) return false;
    if (type==Normal && ((initial==Low && used[0]!=1) ||
        (initial==Both && used[0]!=3) || (initial==Ultimax && !(used[0]&2)))) return false;
    if (type==EasyFlash && !(used[0]&2)) return false;
    if (type==Ocean) {
        if (banks&(banks-1)) return false;
        for (unsigned i=0;i<banks;++i) if (!used[i]) return false;
        if (banks<64) initial=Both;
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
