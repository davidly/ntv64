#include <cassert>
#include <fstream>
#include "drive.hxx"

uint8_t memory[65536];

static D64 mountDisk(const char *path="platter.d64") {
    D64 disk;
    std::ifstream file(path,std::ios::binary);
    assert(disk.mountFile(file,path));
    return disk;
}

// x64sc 3.9: a transition-free track settles to $88. Following
// sync and $55, $49 and $45 survive but $42 gains a divider pulse.
static void weakTiming() {
    using namespace drive;
    rawDisk=true;
    for (unsigned zone=0;zone<4;++zone) {
        unsigned clocks=32-zone*2;
        auto& t=rawTracks[34];
        t.data.assign(16,0);
        t.speeds.assign(4,uint8_t(0x55*zone));
        auto start=[&]() {
            powerOn(nullptr);
            write(0x1c00,4|(zone<<5));
            write(0x1c0c,0xee);
        };
        start();
        advance(clocks*16);
        assert(byte==0x88 && !sync && processor.fOverflow);
        // Invalid GCR, a long weak field, then a second sync mark.
        t.data={255,255,0x55,0x49,0x45,0x42,0,0,0,0,255,255,0x52,0x55,0x55,0x55};
        auto original=t.data;
        auto capture=[&](bool single) {
            start();
            std::vector<unsigned> weak;
            for (unsigned turn=0;turn<16;++turn) {
                unsigned sample=0;
                for (unsigned i=0;i<t.data.size();++i) {
                    processor.fOverflow=false;
                    if (single) for (unsigned j=0;j<clocks;++j) advance(1);
                    else advance(clocks);
                    if (i==1 || i==11) {
                        assert(sync && !processor.fOverflow);
                    } else if (i>=6 && i<=9) {
                        sample=(sample<<8)|byte;
                    } else if (i!=0 && i!=10) {
                        assert(!sync && processor.fOverflow);
                        assert(byte==(i==5 ? 0x46 : t.data[i]));
                    }
                }
                weak.push_back(sample);
            }
            return weak;
        };
        auto samples=capture(false);
        assert(samples==capture(true) && original==t.data);
        assert(std::any_of(samples.begin(),samples.end(),[&](unsigned v){return v!=samples[0];}));
    }
    rawTracks[34]={};
    powerOn(nullptr);
    puts("1541 weak gaps, nonstandard GCR and sync recovery passed");
}

// Cross the track index in a run of ones. Nine must not reset the
// byte counter. Ten or more must align the following $52 at any offset.
static void shortSync() {
    using namespace drive;
    rawDisk=true;
    for (unsigned length:{9u,10u,11u,17u}) for (unsigned offset=0;offset<8;++offset) {
        powerOn(nullptr);
        auto& t=rawTracks[34];
        t.data.assign(8,0x55);
        t.speeds.assign(2,0);
        write(0x1c00,4);
        write(0x1c0c,0xee);
        unsigned start=56+offset;
        auto bit=[&](unsigned i,unsigned b) {
            unsigned mask=128>>(i%8);
            auto& c=t.data[(i/8)%8];
            c=uint8_t((c&~mask)|(b ? mask : 0));
        };
        bit(start-1,0);
        for (unsigned i=0;i<length;++i) bit(start+i,1);
        for (unsigned i=0;i<8;++i) bit(start+length+i,0x52&(128>>i));
        position=48;
        advance(4*(start-position));
        for (unsigned i=1;i<=length;++i) {
            advance(4);
            assert(sync==(i>=10));
        }
        if (length==9) {
            assert(bitCount==(offset+length)%8);
            continue;
        }
        processor.fOverflow=false;
        advance(31);
        assert(!sync && !processor.fOverflow);
        advance(1);
        assert(processor.fOverflow && byte==0x52);
    }
    rawTracks[34]={};
    powerOn(nullptr);
    puts("1541 sync threshold and index wrap passed");
}

static void rawTiming() {
    using namespace drive;
    // Four consecutive bytes select four speeds. Check the SO pin
    // immediately before and on each byte boundary, including wrap.
    rawDisk=true;
    spinning=halftrack=36;
    auto& track=rawTracks[34];
    track.data={0x55,0x23,0x7e,0x4a};
    track.speeds={0xe4};
    write(0x1c00,4);
    write(0x1c0c,0xee);
    for (int i=0;i<8;++i) {
        processor.fOverflow=false;
        advance(31-2*(i%4));
        assert(!processor.fOverflow);
        advance(1);
        assert(processor.fOverflow && read(0x1c01)==track.data[i%4]);
    }
    // A fastloader can stop and restart the spindle between bits.
    advance(13);
    write(0x1c00,0);
    advance(100);
    write(0x1c00,4);
    processor.fOverflow=false;
    advance(18);
    assert(!processor.fOverflow);
    advance(1);
    assert(processor.fOverflow && byte==0x55);
}

// Compare every clock of a D64 sync mark against the raw bit reader.
// Rotate the G64 stream so the index cuts the mark at each bit offset.
static void compareSync() {
    using namespace drive;
    for (unsigned zone=0;zone<4;++zone) {
        unsigned period=32-2*zone;
        halftrack=spinning=36;
        write(0x1c00,4|(zone<<5));
        auto& track=tracks[18];
        track={0x55,255,255,255,255,255,0x52,0x55};
        auto& raw=rawTracks[34];
        raw.speeds.assign(2,uint8_t(zone*0x55)); // Eight-byte speed-map fixture
        raw.data.resize(track.size());
        std::vector<unsigned> expected;
        for (unsigned offset=0;offset<=8;++offset) {
            rawDisk=offset<8;
            position=phase=bitPhase=bitCount=ones=byte=shift=0;
            sync=false;
            if (rawDisk) {
                unsigned cut=24+offset;
                position=64-cut;
                for (unsigned i=0;i<64;++i) {
                    unsigned src=(i+cut)%64;
                    raw.data[i/8]=uint8_t((raw.data[i/8]<<1)|((track[src/8]>>(7-src%8))&1));
                }
            } else position=track.size()-1;
            for (unsigned clock=0;clock<8*period;++clock) {
                processor.fOverflow=false;
                advance(1);
                unsigned pins=(sync<<9)|(processor.fOverflow<<8)|byte;
                if (!offset) expected.push_back(pins);
                else assert(pins==expected[clock]);
            }
        }
    }
    puts("1541 D64 and rotated G64 sync and byte-ready timing passed");
}

// The whole track passes the head in 200 ms, even when the last
// gap is longer or shorter than the nominal density would suggest.
static void uniformTiming() {
    using namespace drive;
    rawDisk=true;
    for (int size:{6250,6666,7142,7692}) for (int delta:{-50,0,50}) {
        powerOn(nullptr);
        auto& t=rawTracks[34];
        t.speeds.clear();
        t.data.assign(size+delta,0x55);
        t.data.back()=0x4a;
        write(0x1c00,4);
        write(0x1c0c,0xee);
        for (int turn=0;turn<3;++turn) {
            advance(199999);
            assert(position==8*t.data.size()-1 && byte==0x55);
            processor.fOverflow=false;
            advance(1);
            assert(!position && !bitPhase && processor.fOverflow && byte==0x4a);
        }
    }
    // Step between two uniform tracks at a fractional bit position.
    advance(12345);
    rawTracks[35].data.assign(6666,0x55);
    rawTracks[35].speeds.clear();
    halftrack=37;
    advance(200000-12345);
    assert(!position && !bitPhase);
    rawDisk=false;
    puts("1541 uniform G64 rotation and fractional head position passed");
}

// A motor stop freezes the spindle. During settling the spindle runs
// but a CPU slice crossing the boundary must not deliver a stale byte.
static void settleTiming() {
    using namespace drive;
    for (bool raw:{false,true}) for (unsigned zone=0;zone<4;++zone) {
        unsigned period=32-2*zone;
        for (unsigned delay=1;delay<=7;++delay) {
            auto run=[&](unsigned slice) {
                powerOn(nullptr);
                rawDisk=raw;
                tracks[18].assign(8,0x55);
                rawTracks[35]={tracks[18],{uint8_t(zone*0x55),uint8_t(zone*0x55)}};
                write(0x1c02,0x6f);
                write(0x1c0c,0xee);
                unsigned port=zone<<5;
                write(0x1c00,port|4);
                write(0x1c00,port|5);
                assert(halftrack==37 && settle==3000);
                advance(2996);
                write(0x1c00,port|1);
                auto pos=position;
                advance(1);
                assert(pos==position && settle==3);
                write(0x1c00,port|5);
                phase=period-delay;
                bitPhase=(period/2-1)*4;
                bitCount=7;
                processor.fOverflow=false;
                for (unsigned i=0;i<7;i+=slice) advance(slice);
                return std::array<unsigned,7>{position,phase,bitPhase,bitCount,byte,sync,processor.fOverflow};
            };
            auto single=run(1);
            assert(single==run(7));
            if (!raw) assert(single.back()==(delay>=3));
        }
    }
    rawDisk=false;
    powerOn(nullptr);
    puts("1541 motor stop, restart and settling across CPU slices passed");
}

int main() {
    using namespace drive;
    weakTiming();
    shortSync();
    rawTiming();
    compareSync();
    uniformTiming();
    settleTiming();
    // Alternate two independent save overlays and reopen each from
    // disk before checking the previous generation, including the last.
    const char *paths[]={"swapA.d64","swapB.d64"};
    for (auto path:paths) std::filesystem::copy_file("platter.d64",path);
    std::vector<uint8_t> expected[2];
    ram[0x300]=0xa5;
    D64 medium;
#ifdef TEST_ENDURANCE
    constexpr int generations=4096;
#else
    constexpr int generations=32;
#endif
    for (int i=0;i<generations+2;++i) {
        int slot=i%2;
        medium=mountDisk(paths[slot]);
        insert(medium.rawImage(),&medium);
        assert(ram[0x300]==0xa5);
        std::vector<uint8_t> data;
        if (i>=2) {
            assert(medium.load("SLOT",data)==0);
            assert(data==expected[slot]);
        }
        if (i<generations) {
            // Cross sector boundaries and vary the content after byte 255.
            auto& payload=expected[slot];
            payload.resize(254*(1+i%16)+i%5-1);
            for (unsigned j=0;j<payload.size();++j)
                payload[j]=uint8_t(i+j*31+(i>>8));
            payload[0]=uint8_t(i);
            payload[1]=uint8_t(i>>8);
            assert(medium.save(i<2 ? "SLOT" : "@0:SLOT",expected[slot])==0);
        }
    }
    printf("1541 disk exchanges and %d independent overlay saves passed\n",generations);
    auto disk=mountDisk();
    insert(disk.rawImage(),&disk);
    auto stale=mountDisk();
    std::vector<uint8_t> blank(disk.rawImage(),disk.rawImage()+683*256);
    unsigned base=0;
    for (unsigned t=1;t<=35;++t) {
        unsigned count=sectors(t);
        if (t==1 || t==18 || t==25 || t==35) {
            unsigned zone=t==1?3:t==18?2:t==25?1:0;
            unsigned period=32-2*zone;
            halftrack=t*2;
            position=phase=0;
            write(0x1c00,4|(zone<<5));
            advance(4*period+3);
            assert(position==4 && sync);
            processor.fOverflow=false;
            advance(1);
            assert(!sync && position==4 && !processor.fOverflow);
            advance(period-5);
            assert(!processor.fOverflow && position==4);
            advance(1);
            assert(!sync && position==5 && byte==0x52);
            // Exercise the last sector, adjacent to the track wrap.
            auto& track=tracks[t];
            unsigned start=track.size()*(count-1)/count;
            uint8_t block[260]={7};
            for (unsigned j=1;j<=256;++j) {
                block[j]=uint8_t(j+t);
                block[257]^=block[j];
            }
            std::vector<uint8_t> stream(5,255);
            encode(stream,block,260);
            enum Action { exchange, stopMotor, stepAway, resetDrive, uninterrupted };
            auto send=[&](Action action) {
                position=start+23;
                phase=0;
                write(0x1c0c,0xce);
                unsigned port=4|(zone<<5);
                if (action==exchange) insert(disk.rawImage(),&disk);
                if (action==stopMotor) {
                    write(0x1c00,0);
                    write(0x1c00,port);
                }
                if (action==stepAway) {
                    write(0x1c02,0x6f);
                    write(0x1c00,port|1);
                    write(0x1c00,port);
                    assert(halftrack==2*t);
                }
                for (auto b:stream) {
                    write(0x1c01,b);
                    advance(period);
                }
                // Even a complete block is uncommitted until the gate closes.
                if (action==resetDrive) {
                    warmReset();
                    assert(output.empty() && !writeHead && !writing());
                    write(0x1c00,port);
                }
                write(0x1c0c,0xee);
            };
            auto old=track;
            auto prior=mountDisk();
            for (Action action:{exchange,stopMotor,stepAway,resetDrive}) {
                send(action);
                assert(track==old);
                auto unchanged=mountDisk();
                assert(std::equal(prior.rawImage(),prior.rawImage()+683*256,unchanged.rawImage()));
            }
            advance(16000); // allow the head to settle before a fresh gate
            send(uninterrupted);
            std::copy(stream.begin(),stream.end(),old.begin()+start+24);
            assert(track==old);
            auto saved=mountDisk();
            unsigned offset=(base+count-1)*256;
            for (unsigned j=0;j<683*256;++j)
                assert(saved.rawImage()[j]==(j>=offset && j<offset+256 ?
                       block[j-offset+1] : prior.rawImage()[j]));
        }
        base+=count;
    }
    // Calibration followed by a corrupt track, then a valid first
    // track and a disk exchange. Neither can publish a partial format.
    auto before=mountDisk();
    auto firstTrack=tracks[1];
    halftrack=writeHead=2;
    position=0;
    output.assign(firstTrack.size(),0x55);
    std::fill_n(output.begin(),4000,255);
    finishWrite();
    assert(format.next==1);
    output=firstTrack;
    output[5]=0; // illegal header GCR
    finishWrite();
    assert(format.next==1 && format.image.empty());
    output=firstTrack;
    finishWrite();
    assert(format.next==2 && format.image.size()==21*256);
    insert(disk.rawImage(),&disk);
    assert(!format.next && format.image.empty());
    writeHead=2;
    output.assign(firstTrack.size(),0x55);
    std::fill_n(output.begin(),4000,255);
    finishWrite();
    assert(format.next==1 && tracks[1]!=firstTrack);
    warmReset();
    assert(!format.next && tracks[1]==firstTrack);
    assert(stale.publishFormat(blank)!=0);
    blank[357*256+4]=0; // invalid free count
    assert(disk.publishFormat(blank)!=0);
    auto after=mountDisk();
    assert(std::equal(before.rawImage(),before.rawImage()+683*256,after.rawImage()));
    puts("1541 interrupted format, invalid metadata and stale format checks passed");
    puts("1541 variable-rate byte timing, interrupted writes and four density zones passed");
}
