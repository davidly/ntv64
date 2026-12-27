#pragma once
#include <cstdint>

namespace cia {
struct Timer {
    uint16_t latch=0xffff, count=0xffff;
    uint8_t control=0;
    bool toggle=true,pulse=false;

    unsigned hold=0;

    // PHI2 countdown starts after the control write crosses the CIA's
    // input stages. Underflow reloads the latch and holds it for one
    // clock. Cascaded B counts discrete A events instead of PHI2 clocks.
    // Return all underflows so B can count multiple A events in one instruction.
    unsigned advance(unsigned ticks,bool cascade=false) {
        pulse=false;
        if (!(control&1)) return 0;
        if (!cascade && hold) {
            if (ticks<=hold) { hold-=ticks; return 0; }
            ticks-=hold;
            hold=0;
        }
        unsigned first=count+unsigned(cascade || !count);
        if (ticks<first) {
            count-=ticks;
            return 0;
        }
        ticks-=first;
        unsigned period=latch+1u;
        unsigned events=1;
        if (control&8) {
            control&=~1;
            count=latch;
            pulse=ticks==0;
        } else {
            events+=ticks/period;
            unsigned rest=ticks%period;
            pulse=rest==0;
            hold=(!cascade && pulse && latch) ? 1 : 0;
            count=latch-rest+unsigned(!cascade && rest!=0);
        }
        if (events&1) toggle=!toggle;
        return events;
    }
    void configure(uint8_t value) {
        if ((value&1) && !(control&1)) toggle=true;
        if (!(value&1)) hold=0;
        else if (value&16) hold=3;
        else if (!(control&1)) hold=2;
        if (value&16) count=latch;
        control=value&~16;
    }
};

struct Chip {
    Timer timers[2];
    uint8_t mask=0,flags=0;
    bool asserted=false,edge=false,late=false;
    bool irqSampled() const { return asserted && !late; }
    void update() {
        if (!asserted && (flags&mask)) asserted=edge=true;
    }
    void advance(unsigned cycles) {
        auto& a=timers[0];
        auto& b=timers[1];
        unsigned events=a.advance((a.control&32) ? 0 : cycles);
        // No external CNT pulses. The unconnected CNT input floats high.
        unsigned mode=(b.control>>5)&3;
        unsigned ticks=mode==0 ? cycles : mode==1 ? 0 : events;
        if (events) flags|=1;
        unsigned eventsB=b.advance(ticks,mode>=2);
        if (eventsB) flags|=2;
        // A newly asserted IRQ on the last CPU clock missed the poll.
        bool earlierA=(mask&1) && events && (events>1 || !a.pulse);
        bool earlierB=(mask&2) && eventsB &&
                      (eventsB>1 || !b.pulse || (mode>=2 && !a.pulse));
        bool wasAsserted=asserted;
        update();
        late=asserted && !wasAsserted && !earlierA && !earlierB;
    }
    uint8_t read(unsigned reg) {
        if (reg==13) {
            uint8_t status=flags|(asserted ? 128 : 0);
            asserted=late=false;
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
            update();
        } else if (reg>=14) timers[reg-14].configure(value);
        else {
            auto& t=timers[(reg-4)/2];
            if (reg&1) {
                t.latch=(t.latch&255)|(value<<8);
                if (!(t.control&1)) t.count=t.latch;
            } else t.latch=(t.latch&0xff00)|value;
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
