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

static void rawTiming() {
    using namespace drive;
    // Four consecutive bytes select four speeds. Check the SO pin
    // immediately before and on each byte boundary, including wrap.
    rawDisk=true;
    spinning=halftrack=36;
    auto& track=rawTracks[34];
    track.data={0x55,0x23,0x7e,0x42};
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
        raw.speeds.clear();
        raw.zone=zone;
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

int main() {
    using namespace drive;
    rawTiming();
    compareSync();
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
