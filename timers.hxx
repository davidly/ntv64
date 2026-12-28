#pragma once
#include <cstdint>

namespace cia {
// Select original 6526 timing independently of the VIC revision.
inline bool original=false;
struct Timer {
    uint16_t latch=0xffff, count=0xffff;
    uint8_t control=0;
    bool toggle=true,pulse=false;

    // Two PHI2 stages between a count request and the decrement. STOP
    // leaves pending requests in flight. Reload cancels the next decrement.
    unsigned stages=0,load=0;
    void configure(uint8_t value) {
        if ((value&1) && !(control&1)) toggle=true;
        if (value&16) load=2;
        control=value&~16;
    }
    bool clock(bool input) {
        if (stages&2) --count;
        stages=((stages&1)<<1)|((control&1) && input);
        pulse=!count && (stages&2);
        if (pulse) {
            toggle=!toggle;
            if (control&8) {
                stages=0;
                control&=~1;
            }
        }
        if ((load && !--load) || pulse) {
            count=latch;
            stages&=1;
        }
        return pulse;
    }
};
struct Chip {
    Timer timers[2];
    uint8_t mask=0,flags=0;
    bool asserted=false,edge=false;
    unsigned delay=0;
    bool deferNmi=false;
    bool readLast=false;
    unsigned icrBit7Clocks=0;
    bool nmiReady() const { return edge && (!original || !delay); }
    bool irqSampled() const { return asserted && !delay; }
    void update() {
        if (!asserted && (flags&mask)) asserted=edge=true;
    }
    void advance(unsigned cycles) {
        auto& a=timers[0];auto& b=timers[1];
        if (!cycles) return;
        deferNmi=false;
        icrBit7Clocks=icrBit7Clocks>cycles ? icrBit7Clocks-cycles : 0;
        // Skip quiet clocks when B is idle and A cannot reach zero.
        if (!b.stages && !b.load && !(b.control&1) && !a.load &&
            ((!a.stages && !(a.control&1)) ||
             (a.stages==3 && (a.control&33)==1 && a.count>cycles))) {
            if (a.stages) a.count-=cycles;
            delay=delay>cycles ? delay-cycles : 0;
            readLast=a.pulse=b.pulse=false;
            return;
        }
        for (unsigned i=0;i<cycles;++i) {
            if (delay) --delay;
            unsigned mode=(b.control>>5)&3;
            if (a.clock(!(a.control&32))) flags|=1;
            bool bPulse=b.clock(!mode || (mode>=2 && a.pulse));
            if (bPulse && !(original && readLast)) flags|=2;
            readLast=false;
            if (!asserted && (flags&mask)) {
                update();
                delay=original?2:1;
            }
        }
    }
    uint8_t read(unsigned reg) {
        if (reg==13) {
            readLast=true;
            uint8_t status=flags|(asserted && delay<2 ? 128 : 0);
            // An original 6526 clears the sources before the delayed
            // interrupt bit. A second read one clock later can see $80.
            if (icrBit7Clocks==1) status|=128;
            icrBit7Clocks=(original && delay) ? 2:0;
            if (original && delay==1) deferNmi=true;
            if (delay==2) edge=false;
            asserted=false;
            delay=0;
            flags=0;
            return status;
        }
        if (reg>=14) return timers[reg-14].control;
        return timers[(reg-4)/2].count>>((reg&1)*8);
    }
    void write(unsigned reg,uint8_t value) {
        if (reg==13) {
            if (value&128) mask|=value&31;
            else mask&=~value;
            // Masking on the underflow clock can still cancel a pending
            // interrupt. Once asserted, only an ICR read clears it.
            if (original && delay==2 && !(mask&flags)) {
                edge=asserted=false;
                delay=0;
            }
            update();
        } else if (reg>=14) timers[reg-14].configure(value);
        else {
            auto& t=timers[(reg-4)/2];
            if (reg&1) {
                t.latch=(t.latch&255)|(value<<8);
                if (!(t.control&1)) t.count=t.latch;
            } else t.latch=(t.latch&0xff00)|value;
            // Latch writes on the reload clock feed the counter too.
            if (t.pulse) t.count=t.latch;
        }
    }
    uint8_t portB(uint8_t pins) const {
        for (int i=0;i<2;++i) {
            auto& t=timers[i];
            if (!(t.control&2)) continue;
            int bit=64<<i;
            if ((t.control&4) ? t.toggle : t.pulse) pins|=bit;
            else pins&=~bit;
        }
        return pins;
    }
};
inline Chip chips[2];
inline bool timerRegister(unsigned reg) { return (reg>=4 && reg<=7) || reg>=13; }
inline void advance(unsigned cycles) {
    chips[0].advance(cycles);
    chips[1].advance(cycles);
}
}
