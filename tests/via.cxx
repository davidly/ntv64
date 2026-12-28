#include <cassert>
#include "drive.hxx"

uint8_t memory[65536];

int main() {
    // PAL x64sc 3.9, drive 8. STA $180a with $96 followed by
    // independent LDA $180a / LDA $180d probes at these offsets.
    const uint8_t samples[]={0x5a,0xb4,0x69,0xd2,0xa5,0x4b,0x96};
    for (unsigned base:{0x1800u,0x1c00u}) {
        auto& v=base==0x1800 ? drive::serial : drive::mechanism;
        // x64sc: a second STA or LDA four cycles after STA SR does
        // not move the interrupt. STA replaces only the remaining data.
        for (unsigned mode:{8u,24u}) for (bool rewrite:{false,true}) {
            v={};
            drive::write(base+11,mode);
            drive::write(base+14,0x84);
            drive::write(base+10,0x96);
            drive::advance(4);
            if (rewrite) drive::write(base+10,0x96);
            else assert(drive::read(base+10)==(mode==8 ? 0x2d : 0x5a));
            drive::advance(12);
            assert(!v.irq());
            drive::advance(1);
            assert(v.irq());
            uint8_t expected=mode==8 ? (rewrite ? 0x7f : 0xff) : (rewrite ? 0xa5 : 0x96);
            assert(drive::read(base+10)==expected && !v.irq());
        }
        // x64sc 3.9, ACR mode 2. Independent reads after STA SR.
        // A read acknowledges IFR2. Only an idle SR starts a new transfer.
        const uint8_t received[]={0x2d,0x5b,0xb7,0x6f,0xdf,0xbf,0x7f,0xff};
        for (unsigned clock=4;clock<=24;++clock) {
            v={};
            drive::write(base+11,8);
            drive::write(base+14,0x84);
            drive::write(base+10,0x96);
            for (unsigned i=0;i<clock;++i) drive::advance(1);
            assert(drive::read(base+13)==(clock>=17 ? 0x84 : 0));
            assert(drive::read(base+10)==received[std::min(7u,(clock-3)/2)]);
            assert(!v.irq());
            drive::advance(clock<17 ? 16-clock : 16);
            assert(!v.irq());
            drive::advance(1);
            assert(v.irq() && drive::read(base+10)==0xff);
            drive::write(base+11,0);
            drive::advance(24);
            assert(!v.irq());
        }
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
            drive::advance(clock<17 ? 16-clock : 16);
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
    // x64sc 3.9, drive 8. Set SR=$96 before starting T2. The first
    // output and input edges occur at period+2 and 2*period+2.
    const uint8_t in[]={0x96,0x2d,0x5b,0xb7,0x6f,0xdf,0xbf,0x7f,0xff};
    const uint8_t out[]={0x96,0x2d,0x5a,0xb4,0x69,0xd2,0xa5,0x4b,0x96};
    for (unsigned mode:{4u,16u,20u}) for (unsigned low:{0u,1u,2u,255u}) {
        unsigned period=low+2;
        drive::Via v;
        v.write(11,mode);
        v.write(14,0x84);
        v.write(8,low);
        v.write(10,0x96);
        v.write(9,0);
        auto batch=v;
        for (unsigned edge=1;edge<=18;++edge) {
            v.advance(edge==1 ? period+1 : period-1);
            if (edge==16) assert(!v.irq());
            v.advance(1);
            unsigned bits=mode==4 ? edge/2 : (edge+1)/2;
            auto sample=v; // Read independently, without starting another byte.
            assert(sample.read(13,0,0)==(edge>=16 && mode!=16 ? 0xa4 : 0x20));
            assert(sample.read(10,0,0)==(mode==4 ? in[std::min(8u,bits)] :
                   out[mode==16 ? bits%8 : std::min(8u,bits)]));
            assert(!sample.irq());
        }
        batch.advance(18*period+2);
        assert(batch.timer[1]==v.timer[1] && batch.r[10]==v.r[10] && batch.r[13]==v.r[13]);
        if (!low) assert(batch.timer[1]==0xedff);
    }
    // With latch 10, x64sc shows IFR on clock 12. A low-byte read
    // or IFR clear on that clock acknowledges it. A high read does not.
    for (unsigned reg:{4u,8u}) for (unsigned clock=9;clock<=15;++clock) {
        drive::Via v;
        unsigned flag=reg==4 ? 64 : 32;
        v.write(14,128|flag);
        v.write(reg,10);
        v.write(reg+1,0);
        v.advance(clock);
        assert(v.read(13,0,0)==(clock>=12 ? 128|flag : 0));
        for (unsigned access:{reg,reg+1,13u}) {
            auto copy=v;
            if (access==13) copy.write(13,flag);
            else copy.read(access,0,0);
            copy.advance(4);
            assert(copy.irq()==(clock<12 || access==reg+1));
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
    puts("1541 VIA PHI2 and T2 shifts, timer reload and interrupt acknowledgement passed");
}
