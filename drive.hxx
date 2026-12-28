#pragma once
#include <array>
#include <vector>
#include <algorithm>
#include "mos6502.hxx"
#include "d64.hxx"
#include <cstdio>

// Device 8. Low on the IEC cable is a one at the drive's inverting inputs.
namespace drive {
struct Via {
    uint8_t r[16]{};
    uint16_t timer[2]{}, latch=0xffff;
    bool armed[2]{};
    bool irq() const { return r[13]&r[14]&127; }
    void ca1(bool high) { if (high==bool(r[12]&1)) r[13]|=2; }
    void advance(unsigned n,bool holdT1=false) {
        for (int i=0;i<2;++i) {
            if ((!i && holdT1) || (i && (r[11]&32))) continue;
            if (timer[i]<n) {
                if (armed[i]) r[13]|=64>>i;
                if (!i && (r[11]&64)) timer[i]+=latch+2;
                else armed[i]=false;
            }
            timer[i]-=n;
        }
    }
    uint8_t read(unsigned a,uint8_t pa,uint8_t pb) {
        switch (a) {
        case 0:r[13]&=~16; return (r[0]&r[2])|(pb&~r[2]);
        case 1:r[13]&=~2; [[fallthrough]];
        case 15:return (r[1]&r[3])|(pa&~r[3]);
        case 4:case 8:r[13]&=~(a==4?64:32); return timer[a==8];
        case 5:case 9:return timer[a==9]>>8;
        case 6:return latch;
        case 7:return latch>>8;
        case 13:return r[13]|(irq()?128:0);
        case 14:return r[14]|128;
        default:return r[a];
        }
    }
    void write(unsigned a,uint8_t v) {
        switch (a) {
        case 0:r[13]&=~16; break;
        case 1:r[13]&=~2; break;
        case 15:r[1]=v; return;
        case 4:case 6:latch=(latch&0xff00)|v; break;
        case 7:latch=(latch&255)|(v<<8); r[13]&=~64; break;
        case 5:case 9:{
            int i=a==9;
            timer[i]=(v<<8)|(i?r[8]:uint8_t(latch));
            if (!i) latch=timer[i];
            armed[i]=true;
            r[13]&=~(64>>i);
            break;
        }
        case 13:r[13]&=~v; return;
        case 14:if (v&128) r[14]|=v&127; else r[14]&=~v; return;
        }
        r[a]=v;
    }
};
inline Via serial,mechanism;
inline MOS_6502 processor;
inline uint8_t ram[2048],host,byte;
inline const uint8_t *rom=nullptr;
inline bool running=false;
inline unsigned interrupts=0;
inline int64_t balance=0;
inline std::array<std::vector<uint8_t>,43> tracks;
struct RawTrack {
    std::vector<uint8_t> data,speeds;
    unsigned zone=0;
};
inline std::array<RawTrack,84> rawTracks;
inline bool rawDisk=false;
inline unsigned spinning=36;
inline unsigned bitPhase,ones,bitCount;
inline uint8_t shift;
inline unsigned lastTrack=35;
inline unsigned halftrack,position,phase;
inline bool sync,awaitClock;
inline D64 *medium=nullptr;
inline std::vector<uint8_t> output;
inline unsigned writeStart,writeHead;
inline bool writing() { return (mechanism.r[12]&0xe0)==0xc0; }
inline void finishWrite();
inline bool enabled() { return rom!=nullptr; }
inline uint8_t lines() {
    unsigned out=serial.r[0]&serial.r[2];
    bool atn=host&8;
    bool data=(host&32)||(out&2)||(atn!=bool(out&16));
    return (atn?128:0)|((host&16)||(out&8)?4:0)|(data?1:0);
}
inline void setHost(uint8_t pins) {
    if ((host^pins)&8) {
        serial.ca1(pins&8);
        awaitClock=pins&8;
    }
    if (pins&16) awaitClock=false;
    host=pins;
}
inline uint8_t read(uint16_t a) {
    // A15 selects ROM. Upper-half writes cannot alias low RAM.
    if (a>=0x8000) return rom[a&16383];
    switch (a&0x1c00) {
    case 0:case 0x400:return ram[a&2047];
    case 0x1800:{
        // During an interrupted ATN setup the talker has not yet
        // asserted CLK. Keep DOS from treating idle CLK as ready.
        bool setup=awaitClock && interrupts && processor.pc>=0xc000;
        return serial.read(a&15,255,lines()|(setup?4:0));
    }
    case 0x1c00:return mechanism.read(a&15,byte,(sync?0:128)|(medium?16:0));
    default:return a>>8;
    }
}
inline void write(uint16_t a,uint8_t v) {
    if (a>=0x8000) return;
    switch (a&0x1c00) {
    case 0:case 0x400:ram[a&2047]=v; break;
    case 0x1800:
        serial.write(a&15,v);
        break;
    case 0x1c00:
        if (!(a&15) && (v&4)) {
            unsigned step=(v-mechanism.r[0])&3;
            if (step==1 && halftrack<(rawDisk?85:2*lastTrack)) ++halftrack;
            if (step==3 && halftrack>2) --halftrack;
        }
        bool before=writing();
        mechanism.write(a&15,v);
        if (!before && writing()) {
            output.clear();
            writeStart=position;
            writeHead=halftrack;
        } else if (before && !writing() && medium) finishWrite();
    }
}

// Each group of four decoded bytes occupies five bytes on the platter.
inline constexpr uint8_t gcr[]={10,11,18,19,14,15,22,23,9,25,26,27,13,29,30,21};
inline void encode(std::vector<uint8_t>& track,const uint8_t *p,unsigned n) {
    for (unsigned i=0;i<n;i+=4) {
        uint64_t bits=0;
        for (unsigned j=i;j<i+4;++j)
            bits=(bits<<10)|(gcr[p[j]>>4]<<5)|gcr[p[j]&15];
        for (int j=32;j>=0;j-=8) track.push_back(bits>>j);
    }
}
inline unsigned sectors(unsigned t) { return t<=17?21:t<=24?19:t<=30?18:17; }

// Decode the data field between the write-gate edges. Keep the old
// track visible until both the checksum and sidecar publication succeed.
inline void finishWrite() {
    unsigned t=writeHead/2;
    auto& track=tracks[t];
    if (track.empty()) return;
    unsigned s=0;
    while (s+1<sectors(t) && track.size()*(s+1)/sectors(t)<=writeStart) ++s;
    unsigned offset=track.size()*s/sectors(t)+29;
    auto start=std::find(output.begin(),output.end(),255);
    auto first=std::find_if(start,output.end(),[](uint8_t b){return b!=255;});
    // Only accept a standard sector with its data sync after the header.
    unsigned dataPos=writeStart+1+unsigned(first-output.begin());
    if (dataPos+4<offset || dataPos>offset+4) return;
    if (halftrack!=writeHead || (writeHead&1) || first-start<2 ||
        output.end()-first!=325) return;
    uint8_t block[260]{};
    unsigned bits=0,available=0,index=0;
    for (auto it=first;it!=output.end();++it) {
        bits=(bits<<8)|*it;
        available+=8;
        while (available>=5) {
            available-=5;
            unsigned code=(bits>>available)&31;
            auto digit=std::find(gcr,gcr+16,code)-gcr;
            if (digit==16) return;
            block[index/2]=(block[index/2]<<4)|digit;
            ++index;
        }
    }
    uint8_t sum=0;
    for (unsigned i=1;i<=256;++i) sum^=block[i];
    if (block[0]!=7 || sum!=block[257]) return;
    if (medium->writeSector(t,s,block+1)) {
        fprintf(stderr,"1541 save failed on track %u sector %u. Disk now write protected.\n",t,s);
        medium=nullptr;
        return;
    }
    std::copy(first,output.end(),track.begin()+offset);
}

// Exchange media without resetting the 1541 CPU, head, VIAs or uploaded loader.
inline void insert(const uint8_t *image,D64 *target) {
    // A raw test platter defaults to 35 tracks. Extended images have
    // no single standard allocation map, so report write protection.
    sync=false;
    byte=0;
    rawDisk=false;
    lastTrack=target ? target->trackCount() : 35;
    medium=target && target->standard() ? target : nullptr;
    for (unsigned t=lastTrack+1;t<tracks.size();++t) tracks[t].clear();
    output.clear();
    auto bam=image+17*21*256; // track 18, sector 0
    uint8_t id1=bam[162],id2=bam[163];
    for (unsigned t=1;t<=lastTrack;++t) {
        auto& track=tracks[t];
        track.clear();
        int count=sectors(t);
        int length=t<=17?7692:t<=24?7142:t<=30?6666:6250;
        for (int s=0;s<count;++s,image+=256) {
            uint8_t h[]={8,uint8_t(t^s^id1^id2),uint8_t(s),uint8_t(t),id2,id1,15,15};
            track.insert(track.end(),5,255);
            encode(track,h,8);
            track.insert(track.end(),9,0x55);
            track.insert(track.end(),5,255);
            uint8_t block[260]={7};
            for (int i=0;i<256;++i) {
                block[i+1]=image[i];
                block[257]^=image[i];
            }
            encode(track,block,260);
            track.resize(length*(s+1)/count,0x55);
        }
    }
}

// G64 version zero stores alternating whole and half tracks. Validate
// every referenced block before replacing the disk in the running drive.
inline bool insertG64(std::istream& file) {
    file.seekg(0,std::ios::end);
    auto size=file.tellg();
    if (size<12 || size>8*1024*1024) return false;
    file.seekg(0);
    std::vector<uint8_t> b(static_cast<size_t>(size));
    if (!file.read(reinterpret_cast<char*>(b.data()),b.size()) ||
        !std::equal(b.begin(),b.begin()+8,"GCR-1541") || b[8]) return false;
    auto word=[&](size_t i) { return unsigned(b[i]) | unsigned(b[i+1])<<8; };
    auto offset=[&](size_t i) { return word(i) | word(i+2)<<16; };
    unsigned count=b[9], start=12+8*count;
    decltype(rawTracks) next;
    if (!count || count>next.size() || start>b.size()) return false;
    for (unsigned i=0;i<count;++i) {
        size_t pos=offset(12+4*i);
        if (!pos) continue;
        if (pos<start || pos>b.size()-2) return false;
        unsigned length=word(pos);
        pos+=2;
        if (!length || length>word(10) || length>b.size()-pos) return false;
        auto& t=next[i];
        t.data.assign(b.begin()+pos,b.begin()+pos+length);
        size_t speed=offset(12+4*(count+i));
        if (speed<4) t.zone=unsigned(speed);
        else {
            unsigned n=(length+3)/4;
            if (speed<start || speed>b.size() || n>b.size()-speed) return false;
            t.speeds.assign(b.begin()+speed,b.begin()+speed+n);
        }
    }
    rawTracks=std::move(next);
    rawDisk=true;
    spinning=36;
    medium=nullptr;
    output.clear();
    position=phase=bitPhase=ones=bitCount=shift=byte=0;
    sync=false;
    return true;
}

inline void powerOn(const uint8_t *firmware) {
    rom=firmware;
    bitPhase=ones=bitCount=shift=0;
    serial={}; mechanism={}; processor={};
    std::fill_n(ram,2048,0);
    spinning=halftrack=36;
    position=phase=host=byte=0;
    sync=awaitClock=false;
    interrupts=0;
    balance=0;
    processor.pc=read(0xfffc)|read(0xfffd)<<8;
    processor.fInterruptDisable=true;
    setHost(memory[0xdd00]|~memory[0xdd02]);
}
inline void mount(const uint8_t *image,const uint8_t *firmware,D64 *target=nullptr) {
    insert(image,target);
    powerOn(firmware);
}

inline void byteReady() {
    if (!sync && (mechanism.r[12]&14)==14) {
        processor.fOverflow=true;
        mechanism.ca1(false);
        mechanism.ca1(true);
    }
}

// Track positions are bits on raw media. Ten consecutive ones reset
// framing. The next zero is the high bit of the first decoded byte.
inline void readRaw(unsigned clocks) {
    // Keep the spindle moving through blank half-tracks. Preserve the
    // angular position when the next track has a different bit count.
    bool blank=rawTracks[halftrack-2].data.empty();
    if (!blank && spinning!=halftrack) {
        size_t old=rawTracks[spinning-2].data.size();
        if (old) position=unsigned(uint64_t(position)*rawTracks[halftrack-2].data.size()/old);
        spinning=halftrack;
    }
    auto& t=rawTracks[spinning-2];
    if (blank) {
        sync=false;
        byte=shift=bitCount=ones=0;
        if (t.data.empty()) return;
    }
    bitPhase+=4*clocks;
    for (;;) {
        position%=unsigned(t.data.size()*8);
        unsigned i=position/8;
        unsigned zone=t.speeds.empty()?t.zone:(t.speeds[i/4]>>(2*(i%4)))&3;
        unsigned period=16-zone;
        if (bitPhase<period) return;
        bitPhase-=period;
        if (blank) { ++position; continue; }
        unsigned bit=(t.data[i]>>(7-position%8))&1;
        ++position;
        ones=bit?std::min(10u,ones+1):0;
        sync=ones==10;
        if (sync) { bitCount=0; continue; }
        shift=uint8_t((shift<<1)|bit);
        if (++bitCount==8) {
            bitCount=0;
            byte=shift;
            byteReady();
        }
    }
}
inline void advance(unsigned n) {
    // A raster interrupt can stretch the talker handshake past the
    // DOS end-of-information timeout. Discount just the interrupted
    // interval for the ROM listener. Uploaded loaders keep real time.
    serial.advance(n,interrupts && processor.pc>=0xc000 && !(serial.r[11]&64));
    mechanism.advance(n);
    unsigned port=mechanism.r[0];
    if (!(port&4)) { sync=false; return; }
    if (rawDisk) { readRaw(n); return; }
    // Density select sets 32, 30, 28 or 26 drive clocks per byte.
    unsigned period=32-2*((port>>5)&3);
    phase+=n;
    if (phase<period) return;
    phase-=period;
    auto& track=tracks[halftrack/2];
    // Swapping to a shorter disk leaves the head beyond its data
    // until the drive steps back in. Never reuse the previous disk.
    if (track.empty()) {
        sync=false;
        byte=0x55;
        return;
    }
    position=(position+1)%track.size();
    byte=track[position];
    sync=byte==255 && track[position?position-1:track.size()-1]==255;
    if (writing()) {
        sync=false;
        if (output.size()<track.size()) output.push_back(mechanism.r[1]);
    }
    byteReady();
}
// Carry fractional clocks and instruction overshoot between IEC accesses.
inline void catchUp(int64_t lag=0) {
    running=true;
    while (balance-lag>=985248 && !processor.jammed) {
        auto count=std::min<int64_t>(60000,(balance-lag)/985248);
        auto ran=processor.emulate(uint16_t(count));
        if (!ran) break;
        balance-=int64_t(ran)*985248;
    }
    if (processor.jammed) balance=0;
    running=false;
}
}
