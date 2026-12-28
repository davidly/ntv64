#include <cassert>
#include "drive.hxx"

uint8_t memory[65536];

int main() {
    // PAL x64sc 3.9, drive 8. STA $180a with $96 followed by
    // independent LDA $180a / LDA $180d probes at these offsets.
    const uint8_t samples[]={0x5a,0xb4,0x69,0xd2,0xa5,0x4b,0x96};
    for (unsigned base:{0x1800u,0x1c00u}) {
        auto& v=base==0x1800 ? drive::serial : drive::mechanism;
        for (unsigned clock=4;clock<=22;++clock) {
            v={};
            drive::write(base+11,24);
            drive::write(base+14,0x84);
            drive::write(base+10,0x96);
            drive::advance(clock);
            assert(drive::read(base+13)==(clock>=17 ? 0x84 : 0));
            assert(v.irq()==(clock>=17));
            assert(drive::read(base+10)==samples[std::min(6u,(clock-4)/2)]);
            assert(!v.irq());
            drive::advance(16);
            assert(!v.irq());
            drive::advance(1);
            assert(v.irq());
            drive::write(base+10,0x35);
            assert(!v.irq());
            drive::write(base+11,0);
            drive::advance(24);
            assert(!v.irq() && drive::read(base+10)==0x35);
        }
    }
    // T1 and T2 coincide. A high-byte read acknowledges neither.
    // Clear only T1, then enable the still-pending T2 via IER.
    for (unsigned latch:{0u,1u,255u,256u,65535u}) {
        drive::Via v;
        v.write(11,64);
        v.write(14,0xc0);
        for (int reg:{4,8}) {
            v.write(reg,uint8_t(latch));
            v.write(reg+1,uint8_t(latch>>8));
        }
        v.advance(latch+1);
        assert(!v.irq());
        v.advance(1);
        v.read(5,0,0);
        v.read(9,0,0);
        assert(v.read(13,0,0)==0xe0);
        v.read(4,0,0);
        assert(v.read(13,0,0)==32);
        v.write(14,0xa0);
        assert(v.irq());
        v.write(13,32);
        assert(!v.irq());
        v.advance(latch+2);
        assert(v.read(13,0,0)==0xc0);
    }
    puts("1541 VIA PHI2 shifts, timer reload and interrupt acknowledgement passed");
}
