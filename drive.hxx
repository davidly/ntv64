#pragma once
#include "machine.hxx"
#include <cstdint>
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
    bool armed[2]{},pb7=true,t2Delay=false,t2Reload=false;
    unsigned t1Remaining=65537;
    unsigned shiftClock=0, shiftEdges=0, edgeDelay=0;
    void timerShift() {
        unsigned mode=r[11]&28;
        if (!shiftEdges) return;
        // The first falling edge outputs bit 7. Sample input on the
        // following rising edge. A full byte takes sixteen T2 borrows.
        if (mode==4) {
            if (shiftEdges&1) r[10]=uint8_t((r[10]<<1)|1);
        } else if (!(shiftEdges&1)) r[10]=uint8_t((r[10]<<1)|(r[10]>>7));
        if (!--shiftEdges) {
            if (mode==16) shiftEdges=16;
            else r[13]|=4;
        }
    }
    void accessShift() {
        r[13]&=~4;
        // Access acknowledges IFR2 without restarting a transfer in progress.
        if (shiftClock || shiftEdges) return;
        // ACR modes 2 and 6 use the system clock for input and output.
        unsigned mode=r[11]&28;
        if (mode==4 || mode==16 || mode==20) shiftEdges=16;
        shiftClock=(mode==8 || mode==24) ? 17 : 0;
    }
    bool irq() const { return r[13]&r[14]&127; }
    void ca1(bool high) { if (high==bool(r[12]&1)) r[13]|=2; }
    void advance(unsigned n,bool holdT1=false) {
        // Output recirculates on falling edges. Input samples CB2
        // high on rising edges, one clock later. Both finish at 17.
        if (shiftClock) {
            bool input=(r[11]&28)==8;
            unsigned steps=std::min(n,shiftClock);
            while (steps--) {
                --shiftClock;
                if (input) {
                    if (shiftClock<16 && !(shiftClock&1)) r[10]=uint8_t((r[10]<<1)|1);
                } else if (shiftClock&1) r[10]=uint8_t((r[10]<<1)|(r[10]>>7));
                if (!shiftClock) r[13]|=4;
            }
        }
        // T1 reloads even in one-shot mode. Only the interrupt and PB7
        // stop repeating. Count the underflow and reload clocks separately.
        if (!holdT1 && n) {
            unsigned clocks=n;
            if (!t1Remaining) t1Remaining=unsigned(latch)+2;
            while (clocks>=t1Remaining) {
                clocks-=t1Remaining;
                t1Remaining=unsigned(latch)+2;
                if (armed[0]) {
                    r[13]|=64;
                    pb7=!pb7;
                    armed[0]=(r[11]&64)!=0;
                }
            }
            t1Remaining=clocks ? t1Remaining-clocks : 0;
            // On the timeout clock the counter reads $ffff. The latch
            // becomes visible on the next clock.
            timer[0]=clocks ? uint16_t(t1Remaining-1) : 0xffff;
        }
        if (!(r[11]&32) && n) {
            if (t2Delay) { --n; t2Delay=false; }
            unsigned mode=r[11]&28;
            if (mode==4 || mode==16 || mode==20) {
                // In T2 shift modes the low byte reloads
                // after each borrow. The high byte counts those borrows.
                while (n--) {
                    // The shift clock follows the low-byte borrow by two clocks.
                    if (edgeDelay && !--edgeDelay) timerShift();
                    if (t2Reload) {
                        timer[1]=(timer[1]&0xff00)|r[8];
                        t2Reload=false;
                    } else {
                        if (!timer[1] && armed[1]) { r[13]|=32; armed[1]=false; }
                        t2Reload=uint8_t(timer[1])==0;
                        if (t2Reload && shiftEdges) edgeDelay=2;
                        --timer[1];
                    }
                }
            } else {
                if (armed[1] && timer[1]<n) {
                    r[13]|=32;
                    armed[1]=false;
                }
                timer[1]-=n;
            }
        }
    }
    uint8_t read(unsigned a,uint8_t pa,uint8_t pb) {
        switch (a) {
        case 0:
            r[13]&=~16;
            pb=(r[0]&r[2])|(pb&~r[2]);
            return (r[11]&128) ? (pb&127)|(pb7?128:0) : pb;
        case 1:r[13]&=~2; [[fallthrough]];
        case 15:return (r[1]&r[3])|(pa&~r[3]);
        case 4:case 8:r[13]&=~(a==4?64:32); return timer[a==8];
        case 5:case 9:return timer[a==9]>>8;
        case 6:return latch;
        case 7:return latch>>8;
        case 10:accessShift(); return r[10];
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
            if (!i) {
                latch=timer[i];
                t1Remaining=unsigned(latch)+2;
                pb7=false;
            } else { t2Delay=true; t2Reload=false; }
            armed[i]=true;
            r[13]&=~(64>>i);
            break;
        }
        case 10:accessShift(); break;
        case 11:
            if ((r[11]^v)&28) shiftClock=shiftEdges=edgeDelay=0;
            // The clock source change reaches T2 on the following cycle.
            if ((r[11]^v)&32) {
                if (v&32) {
                    if (t2Delay) t2Delay=false;
                    else if (!timer[1]-- && armed[1]) { r[13]|=32; armed[1]=false; }
                }
                else t2Delay=true;
            }
            if ((v&128) && !(r[11]&128)) pb7=true;
            break;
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
    // A uniform track makes one revolution in 200000 drive clocks.
    // Accumulate its byte length per clock and consume 200000/8 per bit.
    // An explicit speed map instead specifies quarter clocks per bit.
    unsigned period(unsigned i) const {
        return speeds.empty() ? 25000u : 16u-((speeds[i/4]>>(2*(i%4)))&3);
    }
};
inline std::array<RawTrack,84> rawTracks;
inline bool rawDisk=false;
// Outer tracks absent from a disk image can hold volatile raw data.
// Discard them at every media exchange. G64 stays read-only by default.
inline bool scratchEnabled=false;
inline std::array<std::vector<uint8_t>,8> outer;
inline void resetOuter(bool enabled) {
    scratchEnabled=enabled;
    for (auto& t:outer) t.clear();
}
inline unsigned spinning=36;
inline unsigned bitPhase,ones,bitCount;

// Approximate the 1541 data separator in bit cells. A recorded one
// resets the divider. Without transitions it wraps every four cells.
// Once locked, a long quiet interval also admits spurious transitions.
struct Separator {
    unsigned phase=3, zeros=0;
    int noise=0;
    bool locked=false;
    uint32_t seed=0x1541;
    unsigned randomDelay(unsigned range) {
        // Repeatable across runs, but never reseed at the track index.
        seed=1664525u*seed+1013904223u;
        return (seed>>16)%range;
    }
    unsigned sample(unsigned bit,unsigned period) {
        if (bit) {
            locked=true;
            phase=zeros=0;
            return 1;
        }
        phase=(phase+1)&3;
        // Allow the first cell group after reset to acquire the signal.
        if (!locked) {
            if (zeros<4) { ++zeros; return 0; }
            return phase==0;
        }
        if (++zeros>=4) {
            // Quarter microseconds. First noise after about 18-20 us,
            // then irregular pulses until a recorded transition returns.
            if (zeros==4) noise=72+randomDelay(8)-3*period;
            noise-=int(period);
            if (noise<=int(period/2)) {
                phase=0;
                noise+=9+int(randomDelay(92));
            }
        }
        return phase==0;
    }
};
inline Separator separator;
inline uint8_t shift;
inline unsigned lastTrack=35;
inline unsigned halftrack,position,phase;
inline bool sync,awaitClock;
inline D64 *medium=nullptr;
// A disk edge blocks the write-protect sensor on removal and insertion.
// Allow time for the drive ROM to sample both edges and the empty slot.
inline constexpr unsigned sensorInterval=160000;
inline unsigned changeClocks,settle,stepAge,anchor;
inline void diskChanged() { changeClocks=3*sensorInterval; }
inline bool sensorOpen() {
    if (changeClocks) return changeClocks>sensorInterval && changeClocks<=2*sensorInterval;
    return medium!=nullptr;
}
inline std::vector<uint8_t> output;
inline unsigned writeStart,writeHead;
inline bool writing() { return (mechanism.r[12]&0xe0)==0xc0; }
inline void finishWrite();
inline bool enabled() { return rom!=nullptr; }
inline uint8_t lines() {
    // PB1, PB3 and PB4 are pulled high when configured as inputs.
    unsigned out=serial.r[0]|(0x1a&~serial.r[2]);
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
// Unmapped reads retain the last value driven on the 1541 bus,
// including a provisional read before an indexed page crossing.
inline uint8_t dataBus;
inline uint8_t readPins(uint16_t a) {
    // A15 selects ROM. Upper-half writes cannot alias low RAM.
    if (a>=0x8000) return rom[a&16383];
    switch (a&0x1c00) {
    case 0:case 0x400:return ram[a&2047];
    case 0x1800:{
        // During an interrupted ATN setup the talker has not yet
        // asserted CLK. Keep DOS from treating idle CLK as ready.
        bool setup=awaitClock && interrupts && processor.pc>=0xc000;
        return serial.read(a&15,255,0x1a|lines()|(setup?4:0));
    }
    // Undriven stepper, motor, LED and density pins read high.
    case 0x1c00:return mechanism.read(a&15,byte,(sync?0:128)|(sensorOpen()?16:0)|0x6f);
    default:return dataBus;
    }
}
inline uint8_t read(uint16_t a) { return dataBus=readPins(a); }
inline void write(uint16_t a,uint8_t v) {
    dataBus=v;
    if (a>=0x8000) return;
    switch (a&0x1c00) {
    case 0:case 0x400:ram[a&2047]=v; break;
    case 0x1800:
        serial.write(a&15,v);
        break;
    case 0x1c00:
        // The ROM initializes the output latch before enabling the pins.
        if (!(a&15) && (v&4) && (mechanism.r[2]&7)==7) {
            if (!stepAge) anchor=halftrack;
            unsigned previous=halftrack;
            unsigned step=(v-mechanism.r[0])&3;
            if (step==1 && halftrack<(rawDisk?85:84)) ++halftrack;
            if (step==3 && halftrack>2) --halftrack;
            if (previous!=halftrack) {
                writeHead=0;
                // Approximate inertia. A complete electrical cycle with
                // less than 1 ms between phases can leave the rotor in
                // its original detent. Allow 3 ms to settle per step.
                stepAge=1000;
                settle=std::min(16000u,settle+3000);
                if (anchor+4==halftrack || anchor==halftrack+4) halftrack=anchor;
            }
        }
        bool before=writing();
        mechanism.write(a&15,v);
        if (!before && writing()) {
            output.clear();
            writeStart=position;
            writeHead=medium && !changeClocks && (mechanism.r[0]&4) ? halftrack : 0;
        } else if (before && !writing() && medium && writeHead) finishWrite();
        if (!(mechanism.r[0]&4)) writeHead=0;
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

inline bool decode(const uint8_t *src,uint8_t *dst,unsigned size) {
    unsigned bits=0,available=0;
    for (unsigned i=0;i<size*2;++i) {
        if (available<5) {
            bits=(bits<<8)|*src++;
            available+=8;
        }
        available-=5;
        unsigned code=(bits>>available)&31;
        auto digit=std::find(gcr,gcr+16,code)-gcr;
        if (digit==16) return false;
        if (i&1) dst[i/2]|=digit;
        else dst[i/2]=digit<<4;
    }
    return true;
}
inline bool decodeData(const uint8_t *src,uint8_t *block) {
    if (!decode(src,block,260) || block[0]!=7) return false;
    uint8_t sum=0;
    for (unsigned i=1;i<=256;++i) sum^=block[i];
    return sum==block[257];
}

// DOS first measures a revolution with a long sync and gap. Keep this
// pattern on the virtual platter only. Sector images cannot represent it.
struct Format {
    std::vector<uint8_t> image;
    unsigned next=0;
    uint8_t id1=0,id2=0;
    bool directory=false,bam=false;
};
inline Format format;
inline void formatTrack(unsigned t) {
    auto& track=tracks[t];
    auto begin=output.end()-track.size();
    auto syncStart=std::find(begin,output.end(),255);
    auto gap=std::find_if(syncStart,output.end(),[](uint8_t b){return b!=255;});
    if (gap-syncStart>int(track.size()/4) && gap!=output.end() &&
        std::all_of(gap,output.end(),[](uint8_t b){return b==0x55;})) {
        if (t==1) {
            format={};
            format.next=1;
        }
        if (t!=format.next) return;
        for (size_t i=0;i<track.size();++i)
            track[(position+1+i)%track.size()]=begin[i];
        return;
    }
    if (t!=format.next) return;
    // Repack validated sectors into the same evenly spaced layout
    // used when mounting a D64. This keeps later sector writes aligned.
    std::vector<uint8_t> packed(track.size(),0x55),data;
    auto it=begin;
    auto field=[&](int length) {
        auto first=std::find(it,output.end(),255);
        it=std::find_if(first,output.end(),[](uint8_t b){return b!=255;});
        return it-first>=2 && output.end()-it>=length;
    };
    uint8_t id1=format.id1,id2=format.id2;
    for (unsigned s=0;s<sectors(t);++s) {
        uint8_t h[8],block[260];
        if (!field(10) || !decode(&*it,h,8)) return;
        if (t==1 && s==0) { id1=h[5]; id2=h[4]; }
        if (h[0]!=8 || h[1]!=(t^s^id1^id2) || h[2]!=s || h[3]!=t ||
            h[4]!=id2 || h[5]!=id1) return;
        auto dst=packed.begin()+track.size()*s/sectors(t);
        std::fill_n(dst,5,255);
        std::copy_n(it,10,dst+5);
        it+=10;
        if (!field(325) || !decodeData(&*it,block)) return;
        std::fill_n(dst+24,5,255);
        std::copy_n(it,325,dst+29);
        it+=325;
        data.insert(data.end(),block+1,block+257);
    }
    format.image.insert(format.image.end(),data.begin(),data.end());
    format.id1=id1;
    format.id2=id2;
    ++format.next;
    track.swap(packed);
}

// Decode the data field between the write-gate edges. Keep the old
// track visible until both the checksum and sidecar publication succeed.
inline void finishWrite() {
    unsigned t=writeHead/2;
    auto& track=tracks[t];
    if (track.empty() || !medium || halftrack!=writeHead || (writeHead&1)) return;
    if (output.size()>=track.size()) {
        formatTrack(t);
        return;
    }
    unsigned s=0;
    while (s+1<sectors(t) && track.size()*(s+1)/sectors(t)<=writeStart) ++s;
    unsigned offset=track.size()*s/sectors(t)+29;
    auto start=std::find(output.begin(),output.end(),255);
    auto first=std::find_if(start,output.end(),[](uint8_t b){return b!=255;});
    // Only accept a standard sector with its data sync after the header.
    unsigned dataPos=writeStart+1+unsigned(first-output.begin());
    if (dataPos+4<offset || dataPos>offset+4) return;
    if (first-start<2 || output.end()-first!=325) return;
    uint8_t block[260];
    if (!decodeData(&*first,block)) return;
    bool failed=false;
    if (format.next) {
        // The ROM writes the allocation map and empty directory after
        // verifying the tracks. Never publish a partially formatted D64.
        if (format.next!=36 || t!=18 || s>1) return;
        if (s==0 && (block[1]!=18 || block[2]!=1 || block[3]!=0x41 ||
                     block[163]!=format.id1 || block[164]!=format.id2)) return;
        if (s==1 && (block[1]!=0 || block[2]!=255)) return;
        std::copy_n(block+1,256,format.image.begin()+(357+s)*256);
        if (s==0) format.bam=true;
        else format.directory=true;
        if (format.bam && format.directory) {
            failed=medium->publishFormat(format.image)!=0;
            if (!failed) format={};
        }
    } else failed=medium->writeSector(t,s,block+1)!=0;
    if (failed) {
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
    resetOuter(target && target->standard());
    rawDisk=false;
    lastTrack=target ? target->trackCount() : 35;
    medium=target && target->standard() ? target : nullptr;
    for (unsigned t=lastTrack+1;t<tracks.size();++t) tracks[t].clear();
    format={};
    writeHead=0; // A gate opened on the previous disk cannot commit here.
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
            // Encode recorded read errors in the actual bitstream. The
            // 1541 ROM handles retries and chooses the reported DOS code.
            unsigned error=target ? target->sectorError(t,s) : 1;
            if (error==2) h[0]=0xff;
            if (error==9) h[1]^=0xff;
            if (error==11) { h[5]^=0xff; h[1]^=0xff; }
            uint8_t mark=error==3 ? 0x55 : 0xff;
            track.insert(track.end(),5,mark);
            encode(track,h,8);
            track.insert(track.end(),9,0x55);
            track.insert(track.end(),5,mark);
            uint8_t block[260]={7};
            if (error==4) block[0]=0;
            if (error==5) block[257]=0xff;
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
        if (speed>=4) {
            unsigned n=(length+3)/4;
            if (speed<start || speed>b.size() || n>b.size()-speed) return false;
            t.speeds.assign(b.begin()+speed,b.begin()+speed+n);
        }
    }
    format={};
    rawTracks=std::move(next);
    resetOuter(false);
    rawDisk=true;
    spinning=36;
    medium=nullptr;
    writeHead=0;
    output.clear();
    separator={};
    position=phase=bitPhase=ones=bitCount=shift=byte=0;
    sync=false;
    return true;
}

// Reset the electronics without ejecting the disk or moving the head.
// Never close a partially filled write gate through finishWrite().
inline void warmReset() {
    if (format.next && medium) insert(medium->rawImage(),medium);
    output.clear();
    writeHead=writeStart=0;
    serial={}; mechanism={};
    separator={};
    bitPhase=ones=bitCount=shift=0;
    host=byte=0;
    sync=awaitClock=false;
    interrupts=0;
    balance=0;
    processor.soft_reset();
    setHost(memory[0xdd00]|~memory[0xdd02]);
}
inline void powerOn(const uint8_t *firmware) {
    dataBus=0;
    rom=firmware;
    processor={};
    std::fill_n(ram,2048,0);
    spinning=halftrack=36;
    stepAge=settle=changeClocks=0;
    position=phase=0;
    warmReset();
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
    const auto& to=rawTracks[halftrack-2];
    bool blank=to.data.empty();
    if (!blank && spinning!=halftrack) {
        const auto& from=rawTracks[spinning-2];
        if (!from.data.empty()) {
            position%=unsigned(from.data.size()*8);
            unsigned before=from.period(position/8);
            uint64_t angle=(uint64_t(position)*before+bitPhase)*to.data.size()/from.data.size();
            position=unsigned(angle/before);
            bitPhase=unsigned(angle%before)*to.period(position/8)/before;
        }
        spinning=halftrack;
    }
    auto& t=rawTracks[spinning-2];
    if (blank || settle) {
        sync=false;
        byte=shift=bitCount=ones=0;
        if (t.data.empty()) return;
    }
    uint64_t elapsed=bitPhase+uint64_t(clocks)*(t.speeds.empty()?t.data.size():4);
    for (;;) {
        position%=unsigned(t.data.size()*8);
        unsigned i=position/8;
        unsigned period=t.period(i);
        if (elapsed<period) { bitPhase=unsigned(elapsed); return; }
        elapsed-=period;
        if (blank || settle) { ++position; continue; }
        unsigned bit=(t.data[i]>>(7-position%8))&1;
        unsigned cell=t.speeds.empty() ? 16-((mechanism.r[0]>>5)&3) : period;
        bit=separator.sample(bit,cell);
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
    // The last settling clock is the first readable clock. A CPU
    // instruction spanning it must not expose earlier bits or bytes.
    if (settle>1 && n>=settle) {
        unsigned muted=settle-1;
        advance(muted);
        n-=muted;
    }
    // A raster interrupt can stretch the talker handshake past the
    // DOS end-of-information timeout. Discount just the interrupted
    // interval for the ROM listener. Uploaded loaders keep real time.
    serial.advance(n,interrupts && processor.pc>=0xc000 && !(serial.r[11]&64));
    mechanism.advance(n);
    stepAge-=std::min(n,stepAge);
    settle-=std::min(n,settle);
    changeClocks-=std::min(n,changeClocks);
    unsigned port=mechanism.r[0];
    if (!(port&4)) { sync=false; return; }
    bool scratch=scratchEnabled && halftrack>=72 && !(halftrack&1) &&
                 (rawDisk ? rawTracks[halftrack-2].data.empty() : halftrack>2*lastTrack);
    if (rawDisk && !scratch) { readRaw(n); return; }
    // Density select sets 32, 30, 28 or 26 drive clocks per byte.
    unsigned period=scratch?32:32-2*((port>>5)&3);
    phase+=n;
    while (phase>=period) {
        phase-=period;
        auto& track=scratch ? outer[halftrack/2-36] : tracks[halftrack/2];
        if (scratch && track.empty() && writing()) track.resize(6250,0x55);
        // Swapping to a shorter disk leaves the head beyond its data
        // until the drive steps back in. Never reuse the previous disk.
        if (track.empty()) {
            sync=false;
            byte=0x55;
            continue;
        }
        position=(position+1)%track.size();
        if (settle && !writing()) { sync=false; byte=0x55; continue; }
        byte=track[position];
        sync=byte==255 && (track[position?position-1:track.size()-1]==255 ||
                           (scratch && track[(position+1)%track.size()]==255));
        if (writing()) {
            sync=false;
            if (scratch) track[position]=mechanism.r[1];
            else if (writeHead) {
                // Calibration and formatting can span multiple revolutions.
                if (output.size()<3*track.size()) output.push_back(mechanism.r[1]);
                else writeHead=0;
            }
        }
        byteReady();
    }
    // Standard D64 sync runs follow a $55 gap. Its trailing one
    // counts toward the ten ones needed for SYNC. The first zero
    // of the marker releases SYNC before the byte-ready pulse.
    if (byte==255 && !scratch && !writing() && phase*8>=period) {
        auto& track=tracks[halftrack/2];
        if (!track.empty()) sync=track[(position+1)%track.size()]==255;
    }
}
// Carry fractional clocks and instruction overshoot between IEC accesses.
inline void catchUp(int64_t lag=0) {
    running=true;
    while (balance-lag>=machine::clockHz && !processor.jammed) {
        auto count=std::min<int64_t>(60000,(balance-lag)/machine::clockHz);
        auto ran=processor.emulate(uint16_t(count));
        if (!ran) break;
        balance-=int64_t(ran)*machine::clockHz;
    }
    if (processor.jammed) balance=0;
    running=false;
}
}
