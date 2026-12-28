#pragma once
#include "cartridge.hxx"
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <filesystem>
#include <sstream>
#include <string>

namespace videoChoice {
enum Standard { Auto, PAL, NTSC };
struct Entry { unsigned size; uint32_t crc; Standard standard; };
inline constexpr Entry cartridges[]={
#include "video-carts.hxx"
};
// Only pin releases that require a standard. Dual-standard games can use tags.
inline constexpr Entry releases[]={
    {174848, 0xbc2f66b4, PAL}, // Raid on Fort Knox Deluxe, PAL release
};

inline Standard selected=Auto, manual=Auto;
inline bool taggedNTSC=false;

inline uint32_t update(uint32_t crc,const uint8_t *data,size_t count) {
    while (count--) {
        crc^=*data++;
        for (int bit=0;bit<8;++bit) crc=(crc>>1)^((crc&1)?0xedb88320u:0);
    }
    return crc;
}

inline Standard lookup(std::istream& db,unsigned size,uint32_t crc) {
    std::string line;
    while (std::getline(db,line)) {
        std::istringstream row(line);
        unsigned bytes;
        uint32_t hash;
        std::string name;
        if (row>>bytes>>std::hex>>hash>>name && size==bytes && hash==crc) {
            if (name=="NTSC") return NTSC;
            if (name=="PAL") return PAL;
        }
    }
    return Auto;
}

inline void start(const char *path) {
    selected=manual=Auto;
    taggedNTSC=false;
    const char *env=std::getenv("NTV64_VIC");
    if (!path || (env && *env && strcmp(env,"auto"))) return;
    std::string name(path);
    name.erase(0,name.find_last_of("/\\")+1);
    for (auto& c:name) if (c>='a' && c<='z') c-=32;
    auto tag=[&](std::string s) {
        return name.find("("+s+")")!=name.npos || name.find("["+s+"]")!=name.npos;
    };
    taggedNTSC=tag("NTSC") && !tag("PAL");
    // Only fingerprint ordinary files. Avoid consuming a pipe before loadProgram.
    std::error_code error;
    if (!std::filesystem::is_regular_file(path,error)) return;
    std::ifstream file(path,std::ios::binary|std::ios::ate);
    auto end=file.tellg();
    if (end<=0 || end>4*1024*1024) return;
    unsigned size=unsigned(end);
    std::vector<uint8_t> bytes(size);
    file.seekg(0);
    if (!file.read(reinterpret_cast<char*>(bytes.data()),size)) return;
    uint32_t crc=~update(~0u,bytes.data(),size);
    const char *user=std::getenv("NTV64_VIDEO_DB");
    if (user && *user) {
        std::ifstream db(user);
        if (!db) std::perror(user);
        else selected=lookup(db,size,crc);
    }
    if (selected==Auto) for (auto entry:releases)
        if (size==entry.size && crc==entry.crc) selected=entry.standard;
}

// CRT headers, CHIP records and the duplicate high half of an Action
// Replay bank are absent from MAME's raw ROM files.
template<size_t N>
inline void cartridge(const Entry (&table)[N]) {
    if (selected!=Auto) return;
    unsigned stride=16384;
    if (cart::hardware==cart::ActionReplay) stride=8192;
    else if (cart::hardware!=cart::SuperSnapshot &&
             !(cart::hardware==cart::Normal && cart::startup==cart::Both)) return;
    unsigned size=(cart::mask+1)*stride;
    uint32_t crc=~0u;
    for (unsigned bank=0;bank<=cart::mask;++bank)
        crc=update(crc,cart::rom.data()+bank*16384,stride);
    for (auto entry:table)
        if (size==entry.size && ~crc==entry.crc) selected=entry.standard;
}

inline const char *model() {
    if (manual!=Auto) return manual==NTSC ? "6567R8" : "6569";
    const char *env=std::getenv("NTV64_VIC");
    if (env && *env && strcmp(env,"auto")) return env;
    return selected==NTSC || (selected==Auto && taggedNTSC) ? "6567R8" : "6569";
}
}
